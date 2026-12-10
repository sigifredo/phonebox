

// own
#include <BatteryList.hpp>

// qt
#include <QDir>
#include <QFile>
#include <QJsonObject>

namespace
{
    QString readText(const QString &path)
    {
        QFile file(path);

        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
    }
} // namespace

QString BatteryList::kindOf(const QString &name)
{
    const QString lower = name.toLower();

    for (const char *word : {"headphone", "headset", "earbud", "airpod", "buds", "auricular"})
        if (lower.contains(QLatin1String(word)))
            return QStringLiteral("headphones");

    for (const char *word : {"mouse", "trackball", "mx master", "raton", "ratón"})
        if (lower.contains(QLatin1String(word)))
            return QStringLiteral("mouse");

    for (const char *word : {"keyboard", "teclado", "keys"})
        if (lower.contains(QLatin1String(word)))
            return QStringLiteral("keyboard");

    for (const char *word : {"controller", "gamepad", "joy-con", "dualsense", "dualshock", "xbox"})
        if (lower.contains(QLatin1String(word)))
            return QStringLiteral("controller");

    return QStringLiteral("other");
}

QJsonArray BatteryList::read()
{
    QJsonArray devices;
    QJsonArray laptop;

#if defined(Q_OS_LINUX)
    const QDir root(QStringLiteral("/sys/class/power_supply"));

    for (const QString &entry : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
    {
        const QString base = root.absoluteFilePath(entry);

        if (readText(base + QStringLiteral("/type")) != QLatin1String("Battery"))
            continue;

        bool ok = false;
        const int level = readText(base + QStringLiteral("/capacity")).toInt(&ok);

        if (!ok)
            continue;

        const QString status = readText(base + QStringLiteral("/status"));
        const bool charging = status == QLatin1String("Charging");
        const bool device = readText(base + QStringLiteral("/scope")) == QLatin1String("Device");

        QString name = readText(base + QStringLiteral("/model_name"));

        if (name.isEmpty())
            name = entry;

        if (device)
            devices.append(QJsonObject{{"name", name}, {"level", level}, {"kind", kindOf(name)}, {"charging", charging}});
        else
            laptop.append(QJsonObject{{"name", name}, {"level", level}, {"kind", QStringLiteral("laptop")}, {"charging", charging}});
    }
#endif

    for (const QJsonValue &value : laptop)
        devices.append(value);

    return devices;
}
