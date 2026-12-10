

// own
#include <AdbClient.hpp>

// qt
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace
{
    QString existing(const QString &path) { return QFileInfo(path).isFile() ? path : QString(); }
} // namespace

QString AdbClient::find(const QString &configured)
{
    if (!configured.isEmpty() && QFileInfo::exists(configured))
        return configured;

#if defined(Q_OS_WIN)
    const QString name = QStringLiteral("adb.exe");
#else
    const QString name = QStringLiteral("adb");
#endif

    QString found = QStandardPaths::findExecutable(name);

    if (!found.isEmpty())
        return found;

    QStringList candidates;

#if defined(Q_OS_WIN)
    const QString local = qEnvironmentVariable("LOCALAPPDATA");

    candidates << QDir(local).filePath(QStringLiteral("Android/Sdk/platform-tools/adb.exe"));

    const QDir winget(QDir(local).filePath(QStringLiteral("Microsoft/WinGet/Packages")));

    for (const QString &package : winget.entryList({QStringLiteral("Google.PlatformTools*")}, QDir::Dirs))
        candidates << winget.filePath(package + QStringLiteral("/platform-tools/adb.exe"));
#else
    const QString home = QDir::homePath();

    candidates << QDir(home).filePath(QStringLiteral("Android/Sdk/platform-tools/adb")) << QDir(home).filePath(QStringLiteral("Library/Android/sdk/platform-tools/adb")) << QStringLiteral("/opt/homebrew/bin/adb") << QStringLiteral("/usr/local/bin/adb") << QStringLiteral("/usr/bin/adb") << QStringLiteral("/usr/lib/android-sdk/platform-tools/adb");
#endif

    for (const QString &candidate : std::as_const(candidates))
    {
        found = existing(candidate);

        if (!found.isEmpty())
            return found;
    }

    return {};
}

AdbClient::Result AdbClient::run(const QString &adb, const QStringList &arguments, int timeoutMs)
{
    QProcess process;
    Result result;

    process.setProcessChannelMode(QProcess::MergedChannels);
    process.setWorkingDirectory(QDir::tempPath());
    process.start(adb, arguments);

    if (!process.waitForFinished(timeoutMs))
    {
        process.kill();
        process.waitForFinished(1000);
        result.timedOut = true;

        return result;
    }

    result.exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
    result.output = QString::fromUtf8(process.readAll());

    return result;
}
