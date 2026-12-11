

// own
#include <Agent.hpp>
#include <AppPaths.hpp>
#include <CommandLine.hpp>
#include <ConfigStore.hpp>
#include <Log.hpp>
#include <SettingsWindow.hpp>
#include <SingleInstance.hpp>
#include <StatusWindow.hpp>
#include <Tray.hpp>

// qt
#include <QApplication>
#include <QFile>
#include <QTextStream>

#define CLASS_NAME "main"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"
#define PHONEBOX_WARNING() qWarning().noquote() << "[" CLASS_NAME "]"

namespace
{
    /// @brief Escribe, una por línea, las series ignoradas (sin espacios ni repetidas). false si el archivo ya existe o no se puede escribir.
    bool writeIgnoredUsb(const QString &outputPath)
    {
        QFile output(outputPath);

        // Solo un archivo nuevo: nunca se pisa uno que ya existe.
        if (!output.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return false;

        QStringList written;
        QTextStream stream(&output);

        for (const QString &serial : ConfigStore(AppPaths::configPath()).ignoredDeviceSerials())
        {
            const QString trimmed = serial.trimmed();

            if (trimmed.isEmpty() || trimmed.contains(QRegularExpression(QStringLiteral("\\s"))) || written.contains(trimmed))
                continue;

            written.append(trimmed);
            stream << trimmed << '\n';
        }

        return true;
    }
} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    QCoreApplication::setApplicationName(QStringLiteral("phonebox-server"));
    QCoreApplication::setApplicationVersion(QStringLiteral(PHONEBOX_VERSION));
    QApplication::setQuitOnLastWindowClosed(false);

    const CommandLine options = CommandLine::parse(app.arguments());

    if (!options.error.isEmpty())
    {
        QTextStream(stderr) << options.error << Qt::endl;

        return 2;
    }

    if (!options.configPath.isEmpty())
        AppPaths::setConfigPath(options.configPath);

    // Los instaladores antiguos esperan una sola línea.
    if (options.printInstallDir)
    {
        if (!options.writeIgnoredUsb.isEmpty() && !writeIgnoredUsb(options.writeIgnoredUsb))
            return 1;

        QTextStream(stdout) << AppPaths::installDir() << Qt::endl;

        return 0;
    }

    // Una sola instancia: un segundo arranque abre los ajustes de la primera y termina. Tras un reinicio, la anterior puede estar cerrándose.
    SingleInstance single(options.port);

    if (!single.acquire(options.restart ? 15000 : 0))
        return 0;

    Log::open();

    if (options.configPath.isEmpty())
        ConfigStore(AppPaths::configPath()).writeDefaultFile();

    Agent agent(options.port);
    const QString error = agent.start();

    if (!error.isEmpty())
    {
        PHONEBOX_WARNING() << error;

        return 1;
    }

    StatusWindow window(agent);
    SettingsWindow settings(agent);

    QObject::connect(&window, &StatusWindow::settingsRequested, &settings, &SettingsWindow::present);
    std::unique_ptr<Tray> tray;

    if (Tray::available())
    {
        tray = std::make_unique<Tray>(agent, window);
        QObject::connect(tray.get(), &Tray::settingsRequested, &settings, &SettingsWindow::present);
    }
    else
    {
        // Sin bandeja la ventana es la única forma de ver el agente.
        PHONEBOX_INFO() << "el sistema no tiene bandeja: se muestra la ventana";
        window.present();
    }

    QObject::connect(&single, &SingleInstance::activated, &app, [&window] { window.present(); });
    QObject::connect(&app, &QApplication::aboutToQuit, &agent, [&agent] { agent.stop(); });

    return app.exec();
}
