

// own
#include <AppPaths.hpp>
#include <Log.hpp>

// qt
#include <QCoreApplication>
#include <QTextStream>

#define CLASS_NAME "main"
#define PHONEBOX_INFO() qInfo() << "[" CLASS_NAME "]"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QCoreApplication::setApplicationName(QStringLiteral("PhoneBoxAgent"));
    QCoreApplication::setApplicationVersion(QStringLiteral(PHONEBOX_VERSION));

    const QStringList args = app.arguments();

    for (int i = 1; i < args.size(); ++i)
        if (args[i] == QLatin1String("--config") && i + 1 < args.size())
            AppPaths::setConfigPath(args[++i]);

    if (args.contains(QStringLiteral("--print-install-dir")))
    {
        QTextStream(stdout) << AppPaths::installDir() << Qt::endl;

        return 0;
    }

    Log::open();
    PHONEBOX_INFO() << "versión" << PHONEBOX_VERSION << "en" << AppPaths::os();

    return 0;
}
