

// own
#include <AppPaths.hpp>
#include <StatusWindow.hpp>
#include <Texts.hpp>

// qt
#include <QDesktopServices>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QUrl>

namespace
{
    QLabel *value()
    {
        auto *label = new QLabel;

        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setWordWrap(true);

        return label;
    }

    void openPath(const QString &path) { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); }
} // namespace

StatusWindow::StatusWindow(Agent &agent, QWidget *parent)
    : QWidget(parent)
    , adb_(value())
    , agent_(agent)
    , devices_(value())
    , phone_(value())
    , ports_(value())
{
    setWindowTitle(QStringLiteral("PhoneBox"));
    setWindowIcon(QIcon(QStringLiteral(":/assets/phonebox.ico")));
    setMinimumWidth(460);

    auto *form = new QFormLayout;

    form->addRow(Texts::txt("Versión", "Version", "Version"), new QLabel(QStringLiteral(PHONEBOX_VERSION)));
    form->addRow(Texts::txt("Teléfono", "Phone", "Téléphone"), phone_);
    form->addRow(Texts::txt("Dispositivos", "Devices", "Appareils"), devices_);
    form->addRow(QStringLiteral("adb"), adb_);
    form->addRow(Texts::txt("Puertos", "Ports", "Ports"), ports_);
    form->addRow(Texts::txt("Ajustes", "Settings", "Réglages"), [&]
                 {
                     auto *label = value();

                     label->setText(AppPaths::configPath());

                     return label;
                 }());

    auto *buttons = new QHBoxLayout;
    auto *settings = new QPushButton(Texts::txt("Ajustes...", "Settings...", "Réglages..."));
    auto *folder = new QPushButton(Texts::txt("Carpeta de ajustes", "Settings folder", "Dossier des réglages"));
    auto *file = new QPushButton(Texts::txt("Archivo de ajustes", "Settings file", "Fichier des réglages"));
    auto *log = new QPushButton(Texts::txt("Registro", "Log", "Journal"));

    connect(settings, &QPushButton::clicked, this, &StatusWindow::settingsRequested);
    connect(folder, &QPushButton::clicked, this, [] { openPath(AppPaths::configDir()); });
    connect(file, &QPushButton::clicked, this, [] { openPath(AppPaths::configPath()); });
    connect(log, &QPushButton::clicked, this, [] { openPath(AppPaths::logPath()); });

    buttons->addWidget(settings);
    buttons->addWidget(folder);
    buttons->addWidget(file);
    buttons->addWidget(log);
    buttons->addStretch();

    auto *layout = new QVBoxLayout(this);

    layout->addLayout(form);
    layout->addLayout(buttons);

    connect(&timer_, &QTimer::timeout, this, &StatusWindow::refresh);
    timer_.start(1000);
    refresh();
}

void StatusWindow::present()
{
    refresh();
    show();
    raise();
    activateWindow();
}

void StatusWindow::refresh()
{
    const QString via = agent_.via();
    const QString path = agent_.adb().adbPath();

    phone_->setText(via.isEmpty() ? Texts::txt("Esperando al teléfono", "Waiting for the phone", "En attente du téléphone") : Texts::txt("Conectado (%1)", "Connected (%1)", "Connecté (%1)").arg(via));
    devices_->setText(agent_.adb().allDevices().join(QStringLiteral(", ")).isEmpty() ? QStringLiteral("-") : agent_.adb().allDevices().join(QStringLiteral(", ")));
    adb_->setText(path.isEmpty() ? Texts::txt("No encontrado: instala las platform-tools o indica adbPath en los ajustes", "Not found: install the platform-tools or set adbPath in the settings", "Introuvable : installez les platform-tools ou indiquez adbPath dans les réglages") : path);

    QString ports = Texts::txt("local %1, USB %2", "local %1, USB %2", "local %1, USB %2").arg(agent_.port()).arg(agent_.usbPort());

    if (agent_.lanPort() > 0)
        ports += QStringLiteral(", Wi-Fi %1").arg(agent_.lanPort());

    ports_->setText(ports);
}
