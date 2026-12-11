

// own
#include <PrivacyMonitor.hpp>

// qt
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>

namespace
{
    QString readText(const QString &path)
    {
        QFile file(path);

        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }

    QString commOf(int pid) { return readText(QStringLiteral("/proc/%1/comm").arg(pid)).trimmed(); }
} // namespace

PrivacyMonitor::PrivacyMonitor(std::function<QPair<bool, bool>()> wanted, QObject *parent)
    : QObject(parent)
    , wanted_(std::move(wanted))
{
    timer_.setInterval(2000);
    connect(&timer_, &QTimer::timeout, this, &PrivacyMonitor::refresh);
    timer_.start();
}

int PrivacyMonitor::alsaOwner(const QString &status)
{
    if (!status.contains(QLatin1String("state: RUNNING")))
        return 0;

    static const QRegularExpression owner(QStringLiteral("owner_pid\\s*:\\s*(\\d+)"));
    const QRegularExpressionMatch match = owner.match(status);

    return match.hasMatch() ? match.captured(1).toInt() : -1;
}

QStringList PrivacyMonitor::cameraApps() const { return camera_; }

QJsonValue PrivacyMonitor::json() const
{
    if (!on_)
        return QJsonValue(QJsonValue::Null);

    return QJsonObject{{"mic", !mic_.isEmpty()}, {"camera", !camera_.isEmpty()}, {"micApps", QJsonArray::fromStringList(mic_)}, {"cameraApps", QJsonArray::fromStringList(camera_)}};
}

QStringList PrivacyMonitor::micApps() const { return mic_; }

void PrivacyMonitor::refresh()
{
    const QPair<bool, bool> wanted = wanted_();

    on_ = wanted.first || wanted.second;
    mic_ = wanted.first ? readMic() : QStringList();
    camera_ = wanted.second ? readCamera() : QStringList();
}

QStringList PrivacyMonitor::readCamera()
{
    QStringList apps;

#if defined(Q_OS_LINUX)
    if (QDir(QStringLiteral("/dev")).entryList({QStringLiteral("video*")}, QDir::System | QDir::Files | QDir::NoDotAndDotDot).isEmpty())
        return apps;

    for (const QString &entry : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
    {
        bool ok = false;
        const int pid = entry.toInt(&ok);

        if (!ok)
            continue;

        // Un proceso de otro usuario no deja listar sus descriptores: se salta.
        const QDir fds(QStringLiteral("/proc/%1/fd").arg(pid));

        for (const QString &fd : fds.entryList(QDir::NoDotAndDotDot | QDir::System | QDir::Files))
            if (QFileInfo(fds.absoluteFilePath(fd)).symLinkTarget().startsWith(QLatin1String("/dev/video")))
            {
                const QString name = commOf(pid);

                apps.append(name.isEmpty() ? entry : name);

                break;
            }
    }

    apps.removeDuplicates();
#endif

    return apps;
}

QStringList PrivacyMonitor::readMic()
{
    QStringList apps;

#if defined(Q_OS_LINUX)
    QDirIterator it(QStringLiteral("/proc/asound"), {QStringLiteral("status")}, QDir::Files, QDirIterator::Subdirectories);

    while (it.hasNext())
    {
        const QString path = it.next();

        // pcmNc = captura.
        if (!path.contains(QLatin1String("c/sub")))
            continue;

        const int owner = alsaOwner(readText(path));

        if (owner == 0)
            continue;

        const QString name = owner > 0 ? commOf(owner) : QString();

        apps.append(name.isEmpty() ? QStringLiteral("microphone") : name);
    }

    apps.removeDuplicates();
#endif

    return apps;
}
