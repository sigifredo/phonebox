

// own
#include <ToolRunner.hpp>

// qt
#include <QProcess>

bool ToolRunner::run(const QString &program, const QStringList &args, QByteArray *output, int timeoutMs)
{
    QProcess process;

    process.setProcessChannelMode(QProcess::SeparateChannels);
    process.start(program, args);

    if (!process.waitForStarted(timeoutMs))
        return false;

    if (!process.waitForFinished(timeoutMs))
    {
        process.kill();
        process.waitForFinished(200);

        return false;
    }

    if (output)
        *output = process.readAllStandardOutput();

    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}
