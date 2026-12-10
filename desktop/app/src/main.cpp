

// own
#include <Agent.hpp>
#include <AppPaths.hpp>
#include <CommandLine.hpp>
#include <ConfigStore.hpp>
#include <Log.hpp>
#include <SingleInstance.hpp>
#include <Tray.hpp>

// qt
#include <QApplication>
#include <QDesktopServices>
#include <QFile>
#include <QTextStream>
#include <QUrl>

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

    QCoreApplication::setApplicationName(QStringLiteral("PhoneBoxAgent"));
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

    std::unique_ptr<Tray> tray;

    if (Tray::available())
        tray = std::make_unique<Tray>(agent);
    else
        PHONEBOX_INFO() << "el sistema no tiene bandeja: el agente sigue sin icono";

    QObject::connect(&single, &SingleInstance::activated, &app, [&agent] { QDesktopServices::openUrl(QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(agent.port()))); });
    QObject::connect(&app, &QApplication::aboutToQuit, &agent, [&agent] { agent.stop(); });

    return app.exec();
}
