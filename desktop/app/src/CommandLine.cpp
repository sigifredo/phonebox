

// own
#include <CommandLine.hpp>

CommandLine CommandLine::parse(const QStringList &arguments)
{
    CommandLine options;

    for (int i = 1; i < arguments.size(); ++i)
    {
        const QString &argument = arguments[i];

        if (argument == QLatin1String("--port"))
        {
            bool ok = false;
            const int port = i + 1 < arguments.size() ? arguments[++i].toInt(&ok) : 0;

            if (!ok || port < 1024 || port > 65535)
            {
                options.error = QStringLiteral("--port requires one integer between 1024 and 65535");

                return options;
            }

            options.port = port;
        }
        else if (argument == QLatin1String("--config"))
        {
            if (i + 1 >= arguments.size())
            {
                options.error = QStringLiteral("--config requires a file");

                return options;
            }

            options.configPath = arguments[++i];
        }
        else if (argument == QLatin1String("--print-install-dir"))
        {
            options.printInstallDir = true;
        }
        else if (argument == QLatin1String("--write-ignored-usb"))
        {
            if (i + 1 >= arguments.size())
            {
                options.error = QStringLiteral("--write-ignored-usb requires a file");

                return options;
            }

            options.writeIgnoredUsb = arguments[++i];
        }
        else if (argument == QLatin1String("--restart"))
        {
            options.restart = true;
        }
    }

    return options;
}
