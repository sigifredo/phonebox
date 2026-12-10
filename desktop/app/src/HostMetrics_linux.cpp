

// own
#include <HostMetrics.hpp>

// qt
#include <QDir>
#include <QFile>
#include <QStringList>

namespace
{
    QString readText(const QString &path)
    {
        QFile file(path);

        if (!file.open(QIODevice::ReadOnly))
            return {};

        return QString::fromUtf8(file.readAll());
    }

    /// @brief El valor en kB de una línea de `/proc/meminfo`.
    quint64 meminfoKb(const QString &text, const QString &key)
    {
        for (const QString &line : text.split(QLatin1Char('\n')))
            if (line.startsWith(key + QLatin1Char(':')))
                return line.mid(key.size() + 1).trimmed().section(QLatin1Char(' '), 0, 0).toULongLong();

        return 0;
    }

    /// @brief Interfaces que no son la red real del equipo.
    bool virtualInterface(const QString &name)
    {
        for (const char *prefix : {"lo", "docker", "veth", "br-", "virbr", "vmnet", "tun", "tap"})
            if (name == QLatin1String(prefix) || (name.startsWith(QLatin1String(prefix)) && QLatin1String(prefix) != QLatin1String("lo")))
                return true;

        return false;
    }
} // namespace

QString HostMetrics::cpuName()
{
    for (const QString &line : readText(QStringLiteral("/proc/cpuinfo")).split(QLatin1Char('\n')))
        if (line.startsWith(QStringLiteral("model name")))
            return line.section(QLatin1Char(':'), 1).trimmed();

    return {};
}

double HostMetrics::cpuTemperature()
{
    static const QStringList known = {QStringLiteral("coretemp"), QStringLiteral("k10temp"), QStringLiteral("zenpower"), QStringLiteral("cpu_thermal"), QStringLiteral("acpitz")};

    const QDir hwmon(QStringLiteral("/sys/class/hwmon"));

    for (const QString &name : known)
    {
        for (const QString &entry : hwmon.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        {
            const QString base = hwmon.filePath(entry);

            if (readText(base + QStringLiteral("/name")).trimmed() != name)
                continue;

            // Preferir la temperatura del paquete (Intel) o de Tctl/Tdie (AMD); si no, la primera.
            QString chosen = QStringLiteral("temp1_input");

            for (int i = 1; i <= 8; ++i)
            {
                const QString label = readText(base + QStringLiteral("/temp%1_label").arg(i)).trimmed();

                if (label.startsWith(QStringLiteral("Package")) || label == QLatin1String("Tctl") || label == QLatin1String("Tdie"))
                {
                    chosen = QStringLiteral("temp%1_input").arg(i);
                    break;
                }
            }

            bool ok = false;
            const double milli = readText(base + QLatin1Char('/') + chosen).trimmed().toDouble(&ok);

            if (ok)
                return milli / 1000.0;
        }
    }

    return -1;
}

HostMetrics::CpuTimes HostMetrics::cpuTimes()
{
    const QStringList parts = readText(QStringLiteral("/proc/stat")).section(QLatin1Char('\n'), 0, 0).split(QLatin1Char(' '), Qt::SkipEmptyParts);

    if (parts.size() < 5 || parts.first() != QLatin1String("cpu"))
        return {};

    CpuTimes times;

    for (int i = 1; i < parts.size() && i <= 8; ++i)
        times.total += parts[i].toULongLong();

    // ocioso = idle + iowait
    times.idle = parts[4].toULongLong() + (parts.size() > 5 ? parts[5].toULongLong() : 0);

    return times;
}

HostMetrics::Memory HostMetrics::memory()
{
    const QString text = readText(QStringLiteral("/proc/meminfo"));
    const quint64 total = meminfoKb(text, QStringLiteral("MemTotal")) * 1024;
    const quint64 available = meminfoKb(text, QStringLiteral("MemAvailable")) * 1024;

    return {total > available ? total - available : 0, total};
}

HostMetrics::NetBytes HostMetrics::netBytes()
{
    NetBytes bytes;
    const QStringList lines = readText(QStringLiteral("/proc/net/dev")).split(QLatin1Char('\n'));

    // Las dos primeras líneas son el encabezado.
    for (int i = 2; i < lines.size(); ++i)
    {
        const QString name = lines[i].section(QLatin1Char(':'), 0, 0).trimmed();

        if (name.isEmpty() || virtualInterface(name))
            continue;

        const QStringList fields = lines[i].section(QLatin1Char(':'), 1).split(QLatin1Char(' '), Qt::SkipEmptyParts);

        if (fields.size() < 9)
            continue;

        bytes.received += fields[0].toULongLong();
        bytes.sent += fields[8].toULongLong();
    }

    return bytes;
}

HostMetrics::Memory HostMetrics::swap()
{
    const QString text = readText(QStringLiteral("/proc/meminfo"));
    const quint64 total = meminfoKb(text, QStringLiteral("SwapTotal")) * 1024;
    const quint64 free = meminfoKb(text, QStringLiteral("SwapFree")) * 1024;

    return {total > free ? total - free : 0, total};
}

qint64 HostMetrics::uptimeSeconds() { return static_cast<qint64>(readText(QStringLiteral("/proc/uptime")).section(QLatin1Char(' '), 0, 0).toDouble()); }
