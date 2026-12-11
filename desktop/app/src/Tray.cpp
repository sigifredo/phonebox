

// own
#include <AppPaths.hpp>
#include <Autostart.hpp>
#include <PairRequestDialog.hpp>
#include <Texts.hpp>
#include <Tray.hpp>

// qt
#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QUrl>

Tray::Tray(Agent &agent, StatusWindow &window, QObject *parent)
    : QObject(parent)
    , agent_(agent)
    , window_(window)
{
    icon_.setIcon(QIcon(QStringLiteral(":/assets/phonebox.ico")));
    icon_.setToolTip(QStringLiteral("PhoneBox"));

    status_ = menu_.addAction(QString());
    status_->setEnabled(false);
    menu_.addSeparator();

    connect(menu_.addAction(Texts::txt("Abrir PhoneBox", "Open PhoneBox", "Ouvrir PhoneBox")), &QAction::triggered, this, [this] { window_.present(); });
    connect(menu_.addAction(Texts::txt("Ajustes...", "Settings...", "Réglages...")), &QAction::triggered, this, &Tray::settingsRequested);
    connect(menu_.addAction(Texts::txt("Abrir la carpeta de ajustes", "Open settings folder", "Ouvrir le dossier des réglages")), &QAction::triggered, this, [] { QDesktopServices::openUrl(QUrl::fromLocalFile(AppPaths::configDir())); });
    connect(menu_.addAction(Texts::txt("Abrir el registro", "Open the log", "Ouvrir le journal")), &QAction::triggered, this, [] { QDesktopServices::openUrl(QUrl::fromLocalFile(AppPaths::logPath())); });
    menu_.addSeparator();

    autostart_ = menu_.addAction(Texts::txt("Iniciar con el equipo", "Start with computer", "Démarrer avec l'ordinateur"));
    autostart_->setCheckable(true);
    autostart_->setChecked(Autostart::isEnabled());

    connect(autostart_, &QAction::toggled, this, [this](bool enabled)
            {
                if (!Autostart::setEnabled(enabled))
                    autostart_->setChecked(Autostart::isEnabled());
            });

    menu_.addSeparator();

    connect(menu_.addAction(Texts::txt("Salir", "Quit", "Quitter")), &QAction::triggered, qApp, &QApplication::quit);
    connect(&icon_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason)
            {
                if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
                    window_.present();
            });
    // Un teléfono que encontró este PC pide emparejarse: el aviso muestra el número que el usuario compara con el del teléfono.
    connect(&agent_.pairRequests(), &PairRequests::requested, this, [this]
    {
        PairRequests::Pending pending;

        if (!agent_.pairRequests().current(QDateTime::currentMSecsSinceEpoch(), pending))
            return;

        auto *dialog = new PairRequestDialog(agent_.pairRequests(), pending);

        dialog->show();
        dialog->raise();
        dialog->activateWindow();
    });
    connect(&timer_, &QTimer::timeout, this, &Tray::refresh);

    icon_.setContextMenu(&menu_);
    refresh();
    icon_.show();
    timer_.start(2000);
}

bool Tray::available() { return QSystemTrayIcon::isSystemTrayAvailable(); }

void Tray::refresh()
{
    const QString via = agent_.via();

    status_->setText(via.isEmpty() ? Texts::txt("Esperando al teléfono", "Waiting for the phone", "En attente du téléphone") : Texts::txt("Teléfono conectado (%1)", "Phone connected (%1)", "Téléphone connecté (%1)").arg(via));
}
