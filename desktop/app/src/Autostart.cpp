

// own
#include <Autostart.hpp>

// qt
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTextStream>

namespace
{
#if defined(Q_OS_WIN)
    const QString RunKey = QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run");
    const QString RunValue = QStringLiteral("PhoneBox");
#elif defined(Q_OS_MACOS)
    QString plistPath() { return QDir::homePath() + QStringLiteral("/Library/LaunchAgents/net.oxog.phonebox.agent.plist"); }
#else
    QString desktopPath()
    {
        const QString base = qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + QStringLiteral("/.config"));

        return base + QStringLiteral("/autostart/PhoneBox.desktop");
    }
#endif
} // namespace

bool Autostart::isEnabled()
{
#if defined(Q_OS_WIN)
    return QSettings(RunKey, QSettings::NativeFormat).contains(RunValue);
#elif defined(Q_OS_MACOS)
    return QFile::exists(plistPath());
#else
    return QFile::exists(desktopPath());
#endif
}

bool Autostart::setEnabled(bool enabled)
{
    const QString program = QCoreApplication::applicationFilePath();

#if defined(Q_OS_WIN)
    QSettings run(RunKey, QSettings::NativeFormat);

    if (enabled)
        run.setValue(RunValue, QStringLiteral("\"%1\"").arg(QDir::toNativeSeparators(program)));
    else
        run.remove(RunValue);

    return true;
#else
#if defined(Q_OS_MACOS)
    const QString path = plistPath();
    const QString content = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\">\n<dict>\n    <key>Label</key><string>net.oxog.phonebox.agent</string>\n    <key>ProgramArguments</key><array><string>%1</string></array>\n    <key>RunAtLoad</key><true/>\n</dict>\n</plist>\n").arg(program);
#else
    const QString path = desktopPath();
    const QString content = QStringLiteral("[Desktop Entry]\nType=Application\nName=PhoneBox\nExec=\"%1\"\nX-GNOME-Autostart-enabled=true\nTerminal=false\n").arg(program);
#endif

    if (!enabled)
        return !QFile::exists(path) || QFile::remove(path);

    QDir().mkpath(QFileInfo(path).absolutePath());

    QFile file(path);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;

    QTextStream(&file) << content;

    return true;
#endif
}
