

// own
#include <ConnectionPage.hpp>
#include <PairingCodes.hpp>
#include <Restart.hpp>
#include <Texts.hpp>

// qt
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QVBoxLayout>

namespace
{
    QLabel *selectable(const QString &text = {})
    {
        auto *label = new QLabel(text);

        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setWordWrap(true);

        return label;
    }

    QString hidden(const QString &token) { return token.isEmpty() ? QStringLiteral("-") : token.left(4) + QStringLiteral("••••••••••••") + token.right(3); }
} // namespace

ConnectionPage::ConnectionPage(Agent &agent, QWidget *parent)
    : SettingsPage(parent)
    , agent_(agent)
    , check_(selectable())
    , discoverable_(new QCheckBox(Texts::txt("Dejar que los teléfonos encuentren este PC en la red", "Let phones find this PC on the network", "Laisser les téléphones trouver ce PC sur le réseau")))
    , expires_(new QLabel)
    , hosts_(selectable())
    , link_(selectable())
    , pair_(new QPushButton(Texts::txt("Emparejar un teléfono", "Pair a phone", "Associer un téléphone")))
    , port_(new QSpinBox)
    , qr_(new QrView)
    , restart_(new QLabel)
    , restartButton_(new QPushButton(Texts::txt("Reiniciar el agente", "Restart the agent", "Redémarrer l'agent")))
    , state_(selectable())
    , tokenLabel_(selectable())
    , usb_(selectable())
    , webhookLabel_(selectable())
    , wifi_(new QCheckBox(Texts::txt("Permitir teléfonos por Wi-Fi", "Allow phones over Wi-Fi", "Autoriser les téléphones en Wi-Fi")))
{
    port_->setRange(1024, 65535);

    auto *regenerate = new QPushButton(Texts::txt("Nueva clave", "New key", "Nouvelle clé"));
    auto *copy = new QPushButton(Texts::txt("Copiar", "Copy", "Copier"));
    auto *regenerateWebhook = new QPushButton(Texts::txt("Nueva clave", "New key", "Nouvelle clé"));
    auto *copyWebhook = new QPushButton(Texts::txt("Copiar", "Copy", "Copier"));

    auto *usbBox = new QGroupBox(QStringLiteral("USB"));
    auto *usbForm = new QFormLayout(usbBox);

    usbForm->addRow(Texts::txt("Estado", "Status", "État"), usb_);

    auto *wifiBox = new QGroupBox(QStringLiteral("Wi-Fi"));
    auto *wifiForm = new QFormLayout(wifiBox);
    auto *tokenRow = new QHBoxLayout;
    auto *webhookRow = new QHBoxLayout;

    tokenRow->addWidget(tokenLabel_, 1);
    tokenRow->addWidget(copy);
    tokenRow->addWidget(regenerate);
    webhookRow->addWidget(webhookLabel_, 1);
    webhookRow->addWidget(copyWebhook);
    webhookRow->addWidget(regenerateWebhook);

    wifiForm->addRow(wifi_);
    wifiForm->addRow(discoverable_);
    wifiForm->addRow(Texts::txt("Puerto", "Port", "Port"), port_);
    wifiForm->addRow(Texts::txt("Estado", "Status", "État"), state_);
    wifiForm->addRow(Texts::txt("Direcciones", "Addresses", "Adresses"), hosts_);
    wifiForm->addRow(Texts::txt("Clave del teléfono", "Phone key", "Clé du téléphone"), tokenRow);
    wifiForm->addRow(Texts::txt("Clave de los webhooks", "Webhook key", "Clé des webhooks"), webhookRow);

    auto *restartRow = new QHBoxLayout;

    restart_->setWordWrap(true);
    restart_->setText(Texts::txt("Los cambios del Wi-Fi se aplican al reiniciar el agente.", "Wi-Fi changes apply when the agent restarts.", "Les changements Wi-Fi s'appliquent au redémarrage de l'agent."));
    restartRow->addWidget(restart_, 1);
    restartRow->addWidget(restartButton_);
    wifiForm->addRow(restartRow);

    auto *pairBox = new QGroupBox(Texts::txt("Emparejar sin cable", "Pair without a cable", "Associer sans câble"));
    auto *pairLayout = new QHBoxLayout(pairBox);
    auto *pairText = new QVBoxLayout;

    pairText->addWidget(pair_);
    pairText->addWidget(new QLabel(Texts::txt("Escanea el QR con la app de PhoneBox del teléfono.", "Scan the QR with the PhoneBox app on the phone.", "Scannez le QR avec l'app PhoneBox du téléphone.")));
    pairText->addWidget(check_);
    pairText->addWidget(expires_);
    pairText->addWidget(link_);
    pairText->addStretch();
    pairLayout->addWidget(qr_);
    pairLayout->addLayout(pairText, 1);

    auto *layout = new QVBoxLayout(this);

    layout->addWidget(usbBox);
    layout->addWidget(wifiBox);
    layout->addWidget(pairBox);
    layout->addStretch();

    link_->setVisible(false);
    qr_->setVisible(false);

    connect(discoverable_, &QCheckBox::toggled, this, &ConnectionPage::changed);
    connect(wifi_, &QCheckBox::toggled, this, &ConnectionPage::changed);
    connect(port_, &QSpinBox::valueChanged, this, &ConnectionPage::changed);
    connect(pair_, &QPushButton::clicked, this, &ConnectionPage::startPairing);
    connect(restartButton_, &QPushButton::clicked, this, [] { Restart::now(); });
    connect(copy, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(lanToken_); });
    connect(copyWebhook, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(webhookToken_); });
    connect(regenerate, &QPushButton::clicked, this, [this]
            {
                lanToken_.clear();
                tokenLabel_->setText(Texts::txt("Se crea una nueva al guardar", "A new one is created on save", "Une nouvelle sera créée à l'enregistrement"));
                emit changed();
            });
    connect(regenerateWebhook, &QPushButton::clicked, this, [this]
            {
                webhookToken_.clear();
                webhookLabel_->setText(Texts::txt("Se crea una nueva al guardar", "A new one is created on save", "Une nouvelle sera créée à l'enregistrement"));
                emit changed();
            });
    connect(&timer_, &QTimer::timeout, this, &ConnectionPage::refresh);
    timer_.start(1000);
}

void ConnectionPage::load(const QJsonObject &config)
{
    const QJsonObject lan = config.value(QStringLiteral("lan")).toObject();
    const QSignalBlocker blockers[] = {QSignalBlocker(wifi_), QSignalBlocker(port_), QSignalBlocker(discoverable_)};

    lanToken_ = lan.value(QStringLiteral("token")).toString();
    port_->setValue(lan.value(QStringLiteral("port")).toInt(8766));
    tokenLabel_->setText(hidden(lanToken_));
    webhookToken_ = lan.value(QStringLiteral("webhookToken")).toString();
    webhookLabel_->setText(hidden(webhookToken_));
    discoverable_->setChecked(lan.value(QStringLiteral("discoverable")).toBool());
    wifi_->setChecked(lan.value(QStringLiteral("enabled")).toBool());
    refresh();
}

void ConnectionPage::store(QJsonObject &config) const
{
    QJsonObject lan = config.value(QStringLiteral("lan")).toObject();

    lan[QStringLiteral("discoverable")] = discoverable_->isChecked();
    lan[QStringLiteral("enabled")] = wifi_->isChecked();
    lan[QStringLiteral("port")] = port_->value();
    lan[QStringLiteral("token")] = lanToken_;
    lan[QStringLiteral("webhookToken")] = webhookToken_;
    config[QStringLiteral("lan")] = lan;
}

QString ConnectionPage::title() const { return Texts::txt("Conexión", "Connection", "Connexion"); }

void ConnectionPage::cancelPairing()
{
    if (pairAttempt_ != 0)
        agent_.pairing().cancel(pairAttempt_);

    pairAttempt_ = 0;
    expiresAt_ = 0;
    link_->setVisible(false);
    qr_->setVisible(false);
    check_->clear();
    expires_->clear();
}

void ConnectionPage::startPairing()
{
    cancelPairing();

    const PairingApi::Context context = agent_.pairingContext();

    if (!context.active)
        return;

    const PairingCodes::Started started = agent_.pairing().start(QDateTime::currentMSecsSinceEpoch());
    const QString link = PairingCodes::link(context.pc, context.fingerprint, context.port, context.hosts, started.code);

    claimsAtStart_ = agent_.pairing().claims();
    expiresAt_ = started.expiresAt;
    pairAttempt_ = started.attempt;
    qr_->setText(link);
    qr_->setVisible(true);
    check_->setText(Texts::txt("Comprueba que el teléfono muestre: %1", "Check that the phone shows: %1", "Vérifiez que le téléphone affiche : %1").arg(PairingCodes::check(context.fingerprint)));
    link_->setText(Texts::txt("¿No puedes escanear? Abre este enlace en el teléfono:\n%1", "Can't scan? Open this link on the phone:\n%1", "Impossible de scanner ? Ouvrez ce lien sur le téléphone :\n%1").arg(link));
    link_->setVisible(true);
    refresh();
}

void ConnectionPage::refresh()
{
    const PairingApi::Context context = agent_.pairingContext();
    const QString via = agent_.via();
    const bool configured = wifi_->isChecked();

    usb_->setText(agent_.adb().connected() ? Texts::txt("Teléfono conectado por USB", "Phone connected over USB", "Téléphone connecté en USB") : agent_.adb().status());
    hosts_->setText(context.hosts.isEmpty() ? QStringLiteral("-") : context.hosts.join(QStringLiteral(", ")));

    if (context.active)
        state_->setText(Texts::txt("Escuchando en el puerto %1", "Listening on port %1", "À l'écoute sur le port %1").arg(context.port));
    else if (!context.portProblem.isEmpty())
        state_->setText(context.portProblem);
    else
        state_->setText(Texts::txt("Apagado", "Off", "Désactivé"));

    // Hace falta reiniciar si lo que se pide no es lo que el agente tiene abierto.
    const bool needsRestart = !context.portProblem.isEmpty() ? configured && port_->value() != context.port : configured != context.active || (context.active && port_->value() != context.port);

    restart_->setVisible(needsRestart);
    restartButton_->setVisible(needsRestart);
    pair_->setEnabled(context.active);
    pair_->setToolTip(context.active ? QString() : Texts::txt("Activa el Wi-Fi y reinicia el agente", "Turn on Wi-Fi and restart the agent", "Activez le Wi-Fi et redémarrez l'agent"));
    Q_UNUSED(via)

    if (pairAttempt_ == 0)
        return;

    const qint64 left = (expiresAt_ - QDateTime::currentMSecsSinceEpoch()) / 1000;

    if (agent_.pairing().claims() > claimsAtStart_)
    {
        cancelPairing();
        expires_->setText(Texts::txt("¡Teléfono emparejado!", "Phone paired!", "Téléphone associé !"));
    }
    else if (left <= 0)
    {
        cancelPairing();
        expires_->setText(Texts::txt("El código venció. Genera otro.", "The code expired. Make a new one.", "Le code a expiré. Générez-en un autre."));
    }
    else
    {
        expires_->setText(Texts::txt("Vence en %1 s", "Expires in %1 s", "Expire dans %1 s").arg(left));
    }
}
