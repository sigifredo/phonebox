

// own
#include <Autostart.hpp>
#include <GeneralPage.hpp>
#include <Texts.hpp>

// qt
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>

GeneralPage::GeneralPage(QWidget *parent)
    : SettingsPage(parent)
    , adbPath_(new QLineEdit)
    , autostart_(new QCheckBox(Texts::txt("Iniciar PhoneBox al abrir la sesión", "Start PhoneBox when I sign in", "Démarrer PhoneBox à l'ouverture de session")))
    , deviceSerial_(new QLineEdit)
    , ignored_(new QPlainTextEdit)
    , nvidia_(new QCheckBox(Texts::txt("Leer la GPU NVIDIA con nvidia-smi", "Read the NVIDIA GPU with nvidia-smi", "Lire le GPU NVIDIA avec nvidia-smi")))
{
    adbPath_->setPlaceholderText(Texts::txt("Vacío: buscarlo solo", "Empty: find it automatically", "Vide : le trouver automatiquement"));
    deviceSerial_->setPlaceholderText(Texts::txt("Vacío: cualquier teléfono por USB", "Empty: any phone over USB", "Vide : n'importe quel téléphone en USB"));
    ignored_->setPlaceholderText(Texts::txt("Un número de serie por línea", "One serial number per line", "Un numéro de série par ligne"));
    ignored_->setMaximumHeight(90);
    ignored_->setObjectName(QStringLiteral("ignoredSerials"));

    auto *browse = new QPushButton(Texts::txt("Elegir...", "Browse...", "Parcourir..."));
    auto *adbRow = new QHBoxLayout;

    adbRow->addWidget(adbPath_);
    adbRow->addWidget(browse);

    auto *form = new QFormLayout(this);

    form->addRow(autostart_);
    form->addRow(QStringLiteral("adb"), adbRow);
    form->addRow(Texts::txt("Teléfono", "Phone", "Téléphone"), deviceSerial_);
    form->addRow(Texts::txt("Teléfonos que no se tocan", "Phones to leave alone", "Téléphones à ignorer"), ignored_);
    form->addRow(nvidia_);

    auto *note = new QLabel(Texts::txt("El agente solo usa un teléfono por USB con la app de PhoneBox instalada. Los teléfonos ignorados nunca reciben el túnel ni se les abre la app.", "The agent only uses a USB phone that has the PhoneBox app. Ignored phones never get the tunnel and the app is never opened on them.", "L'agent n'utilise qu'un téléphone USB avec l'app PhoneBox. Les téléphones ignorés ne reçoivent jamais le tunnel."));

    note->setWordWrap(true);
    form->addRow(note);

    connect(browse, &QPushButton::clicked, this, [this]
            {
                const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("adb"), adbPath_->text());

                if (!path.isEmpty())
                    adbPath_->setText(path);
            });
    connect(adbPath_, &QLineEdit::textEdited, this, &GeneralPage::changed);
    connect(deviceSerial_, &QLineEdit::textEdited, this, &GeneralPage::changed);
    connect(ignored_, &QPlainTextEdit::textChanged, this, &GeneralPage::changed);
    connect(nvidia_, &QCheckBox::toggled, this, &GeneralPage::changed);
    // Iniciar con la sesión no es un ajuste del archivo: se aplica en el acto.
    connect(autostart_, &QCheckBox::clicked, this, [this](bool on)
            {
                if (!Autostart::setEnabled(on))
                    autostart_->setChecked(Autostart::isEnabled());
            });
}

void GeneralPage::load(const QJsonObject &config)
{
    const QSignalBlocker blockers[] = {QSignalBlocker(adbPath_), QSignalBlocker(deviceSerial_), QSignalBlocker(ignored_), QSignalBlocker(nvidia_)};
    QStringList serials;

    for (const QJsonValue &value : config.value(QStringLiteral("ignoredDeviceSerials")).toArray())
        serials.append(value.toString());

    adbPath_->setText(config.value(QStringLiteral("adbPath")).toString());
    autostart_->setChecked(Autostart::isEnabled());
    deviceSerial_->setText(config.value(QStringLiteral("deviceSerial")).toString());
    ignored_->setPlainText(serials.join(QLatin1Char('\n')));
    nvidia_->setChecked(config.value(QStringLiteral("nvidiaSmi")).toBool(true));
}

void GeneralPage::store(QJsonObject &config) const
{
    QJsonArray serials;

    for (const QString &line : ignored_->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts))
        if (!line.trimmed().isEmpty())
            serials.append(line.trimmed());

    const auto textOrNull = [](const QString &text) { return text.trimmed().isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(text.trimmed()); };

    config[QStringLiteral("adbPath")] = textOrNull(adbPath_->text());
    config[QStringLiteral("deviceSerial")] = textOrNull(deviceSerial_->text());
    config[QStringLiteral("ignoredDeviceSerials")] = serials;
    config[QStringLiteral("nvidiaSmi")] = nvidia_->isChecked();
}

QString GeneralPage::title() const { return Texts::txt("General", "General", "Général"); }
