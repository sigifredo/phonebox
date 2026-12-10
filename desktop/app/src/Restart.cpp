

// own
#include <Restart.hpp>

// qt
#include <QCoreApplication>
#include <QProcess>
#include <QStringList>

void Restart::now()
{
    // Mismos argumentos (`--port`, `--config`), con `--restart` una sola vez.
    QStringList arguments = QCoreApplication::arguments().mid(1);

    arguments.removeAll(QStringLiteral("--restart"));
    arguments.prepend(QStringLiteral("--restart"));

    if (QProcess::startDetached(QCoreApplication::applicationFilePath(), arguments))
        QCoreApplication::quit();
}
