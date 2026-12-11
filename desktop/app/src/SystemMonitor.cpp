

// own
#include <ConfigStore.hpp>
#include <SystemMonitor.hpp>

// qt
#include <QDateTime>
#include <QMutexLocker>
#include <QStorageInfo>
#include <QtMath>
#include <QUuid>

namespace
{
    constexpr double Gb = 1024.0 * 1024.0 * 1024.0;
    constexpr int MaxDisks = 8;

    double round1(double value) { return qRound64(value * 10.0) / 10.0; }
} // namespace

SystemMonitor::SystemMonitor(const ConfigStore *config, QObject *parent)
    : QObject(parent)
    , config_(config)
    , cpuName_(HostMetrics::cpuName())
    , runId_(QUuid::createUuid().toString(QUuid::Id128))
{
    timer_.setInterval(1000);

    connect(&timer_, &QTimer::timeout, this, &SystemMonitor::sample);
}

QJsonObject SystemMonitor::read() const
{
    QMutexLocker locker(&lock_);

    return sample_;
}

void SystemMonitor::sample()
{
    const HostMetrics::CpuTimes now = HostMetrics::cpuTimes();
    const quint64 total = now.total - cpuTimes_.total;
    QJsonValue cpu = QJsonValue::Null;

    if (total > 0 && cpuTimes_.total > 0)
        cpu = round1(qBound(0.0, 100.0 * static_cast<double>(total - (now.idle - cpuTimes_.idle)) / static_cast<double>(total), 100.0));

    cpuTimes_ = now;

    const qint64 at = QDateTime::currentMSecsSinceEpoch();
    const HostMetrics::NetBytes bytes = HostMetrics::netBytes();
    double down = 0;
    double up = 0;

    if (netAt_ > 0 && at > netAt_ && bytes.received >= net_.received && bytes.sent >= net_.sent)
    {
        const double seconds = static_cast<double>(at - netAt_) / 1000.0;

        down = static_cast<double>(bytes.received - net_.received) / seconds;
        up = static_cast<double>(bytes.sent - net_.sent) / seconds;
    }

    net_ = bytes;
    netAt_ = at;

    if (ticks_++ % 15 == 0)
        disks_ = readDisks();

    if (config_ != nullptr)
        gpu_.update(config_->get());

    const QJsonArray gpus = gpu_.json();
    const HostMetrics::Memory memory = HostMetrics::memory();
    const HostMetrics::Memory swap = HostMetrics::swap();
    const double temperature = HostMetrics::cpuTemperature();

    QMutexLocker locker(&lock_);

    sample_ = QJsonObject{
        {"cpu", cpu},
        {"cpuTemp", temperature >= 0 ? QJsonValue(round1(temperature)) : QJsonValue(QJsonValue::Null)},
        {"cpuName", cpuName_},
        {"ramUsedGb", round1(static_cast<double>(memory.used) / Gb)},
        {"ramTotalGb", round1(static_cast<double>(memory.total) / Gb)},
        {"gpu", gpus.isEmpty() ? QJsonValue(QJsonValue::Null) : gpus.first()},
        {"netDownBps", static_cast<double>(qRound64(down))},
        {"netUpBps", static_cast<double>(qRound64(up))},
        {"disks", disks_},
        {"uptimeSec", HostMetrics::uptimeSeconds()},
        {"gpus", gpus},
        {"cpuPower", QJsonValue(QJsonValue::Null)},
        {"seq", static_cast<double>(++seq_)},
        {"runId", runId_},
        {"cpuCores", QJsonValue(QJsonValue::Null)},
        {"cpuCoreMaxLoad", QJsonValue(QJsonValue::Null)},
        {"cpuCoreVoltage", QJsonValue(QJsonValue::Null)},
        {"cpuCoresPower", QJsonValue(QJsonValue::Null)},
        {"swapUsedGb", round1(static_cast<double>(swap.used) / Gb)},
        {"swapTotalGb", round1(static_cast<double>(swap.total) / Gb)},
    };
}

void SystemMonitor::start()
{
    // La primera muestra fija la base de la CPU y la red; con la segunda ya hay porcentajes y tasas.
    sample();
    timer_.start();
}

QJsonArray SystemMonitor::readDisks()
{
    QJsonArray disks;

    for (const QStorageInfo &volume : QStorageInfo::mountedVolumes())
    {
        if (!volume.isValid() || !volume.isReady() || volume.isReadOnly() || volume.bytesTotal() < 2 * static_cast<qint64>(Gb))
            continue;

#if !defined(Q_OS_WIN)
        const QString root = volume.rootPath();

        // Solo volúmenes de verdad: nada de instantáneas, particiones de arranque ni sistemas virtuales.
        if (!(root == QLatin1String("/") || root.startsWith(QStringLiteral("/home")) || root.startsWith(QStringLiteral("/mnt/")) || root.startsWith(QStringLiteral("/media/")) || root.startsWith(QStringLiteral("/run/media/")) || root.startsWith(QStringLiteral("/Volumes/"))))
            continue;
#endif

        const double total = volume.bytesTotal();
        const double used = total - volume.bytesFree();
        QString name = volume.rootPath();

        if (name.size() > 1 && name.endsWith(QLatin1Char('/')))
            name.chop(1);

        bool repeated = false;

        for (const QJsonValue &seen : std::as_const(disks))
            repeated = repeated || (seen.toObject().value(QStringLiteral("totalGb")).toDouble() == qRound64(total / Gb) && seen.toObject().value(QStringLiteral("usedGb")).toDouble() == qRound64(used / Gb));

        if (repeated)
            continue;

        disks.append(QJsonObject{{"name", name}, {"usedGb", static_cast<double>(qRound64(used / Gb))}, {"totalGb", static_cast<double>(qRound64(total / Gb))}});

        if (disks.size() == MaxDisks)
            break;
    }

    return disks;
}
