

// own
#include <AppPaths.hpp>

// qt
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSysInfo>

namespace
{
    QString configPathOverride;

    QString homeFolder() { return QDir::homePath(); }

    QString xdgFolder(const char *variable, const QString &fallback)
    {
        const QString value = qEnvironmentVariable(variable);

        return value.isEmpty() ? QDir(homeFolder()).filePath(fallback) : value;
    }

    QString defaultConfigDir()
    {
#if defined(Q_OS_WIN)
        return QDir(qEnvironmentVariable("APPDATA")).filePath(QStringLiteral("PhoneBox"));
#elif defined(Q_OS_MACOS)
        return QDir(homeFolder()).filePath(QStringLiteral("Library/Application Support/PhoneBox"));
#else
        return QDir(xdgFolder("XDG_CONFIG_HOME", QStringLiteral(".config"))).filePath(QStringLiteral("PhoneBox"));
#endif
    }
} // namespace

QString AppPaths::configDir()
{
    if (!configPathOverride.isEmpty())
        return QFileInfo(configPathOverride).absolutePath();

    return defaultConfigDir();
}

QString AppPaths::configPath()
{
    return configPathOverride.isEmpty() ? QDir(defaultConfigDir()).filePath(QStringLiteral("config.json")) : configPathOverride;
}

QString AppPaths::installDir() { return QDir(localDir()).filePath(QStringLiteral("app")); }

QString AppPaths::localDir()
{
#if defined(Q_OS_WIN)
    return QDir(qEnvironmentVariable("LOCALAPPDATA")).filePath(QStringLiteral("PhoneBox"));
#elif defined(Q_OS_MACOS)
    return defaultConfigDir();
#else
    return QDir(xdgFolder("XDG_DATA_HOME", QStringLiteral(".local/share"))).filePath(QStringLiteral("PhoneBox"));
#endif
}

QString AppPaths::logPath() { return QDir(localDir()).filePath(QStringLiteral("agent.log")); }

QString AppPaths::os()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QStringLiteral("linux");
#endif
}

void AppPaths::restrictToOwner(const QString &path)
{
#if !defined(Q_OS_WIN)
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#else
    Q_UNUSED(path)
#endif
}

QString AppPaths::rid()
{
    const bool arm = QSysInfo::currentCpuArchitecture().startsWith(QStringLiteral("arm"));

#if defined(Q_OS_WIN)
    return arm ? QStringLiteral("win-arm64") : QStringLiteral("win-x64");
#elif defined(Q_OS_MACOS)
    return arm ? QStringLiteral("osx-arm64") : QStringLiteral("osx-x64");
#else
    return arm ? QStringLiteral("linux-arm64") : QStringLiteral("linux-x64");
#endif
}

void AppPaths::setConfigPath(const QString &path) { configPathOverride = QFileInfo(path).absoluteFilePath(); }

bool AppPaths::writePrivate(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());

    QSaveFile file(path);

    if (!file.open(QIODevice::WriteOnly))
        return false;

#if !defined(Q_OS_WIN)
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    file.write(data);

    return file.commit();
}
