

// own
#include <AppAudio.hpp>
#include <ControlDeck.hpp>
#include <LevelMeters.hpp>
#include <ToolRunner.hpp>

// qt
#include <QDateTime>
#include <QJsonArray>
#include <QSet>
#include <QStandardPaths>

// std
#include <cmath>
#include <cstring>

namespace
{
    qint64 now() { return QDateTime::currentMSecsSinceEpoch(); }

    QString pactl(const QStringList &args)
    {
        QByteArray out;

        return ToolRunner::run(QStringLiteral("pactl"), args, &out) ? QString::fromUtf8(out) : QString();
    }

    const QSet<QString> &meterWidgets()
    {
        static const QSet<QString> types{QStringLiteral("audio-mixer"), QStringLiteral("app-volume"), QStringLiteral("device-volume"), QStringLiteral("audio-balance"), QStringLiteral("audio-meter")};

        return types;
    }
} // namespace

bool LevelMeters::allowed(const QJsonObject &config)
{
#if defined(Q_OS_LINUX)
    if (!config.value(QStringLiteral("controls")).toObject().value(QStringLiteral("linuxLevels")).toBool())
        return false;

    for (const QJsonValue &page : config.value(QStringLiteral("pages")).toArray())
        if (page.toObject().value(QStringLiteral("enabled")).toBool(true))
            for (const QJsonValue &widget : page.toObject().value(QStringLiteral("widgets")).toArray())
                if (meterWidgets().contains(widget.toObject().value(QStringLiteral("type")).toString()))
                    return true;
#else
    Q_UNUSED(config)
#endif

    return false;
}

LevelMeters &LevelMeters::instance()
{
    static LevelMeters meters;

    return meters;
}

double LevelMeters::peakOf(const QByteArray &data, QByteArray &carry)
{
    const QByteArray all = carry + data;
    const qsizetype whole = all.size() / 4 * 4;
    double peak = 0;

    for (qsizetype i = 0; i < whole; i += 4)
    {
        float sample = 0;

        std::memcpy(&sample, all.constData() + i, 4);

        if (std::isfinite(sample))
            peak = qMax(peak, static_cast<double>(std::fabs(sample)));
    }

    carry = all.mid(whole);

    return qMin(1.0, peak);
}

QJsonObject LevelMeters::read(const QJsonObject &config)
{
    QJsonArray devices;
    QJsonArray sessions;

    if (!allowed(config))
    {
        stopAll();

        return QJsonObject{{"devices", devices}, {"sessions", sessions}};
    }

    lastRead_ = now();
    timer_.start();

    const QString defaultSink = pactl({QStringLiteral("get-default-sink")}).trimmed();
    const QString defaultSource = pactl({QStringLiteral("get-default-source")}).trimmed();

    for (const ControlDeck::Device &device : ControlDeck::parseDevices(pactl({QStringLiteral("list"), QStringLiteral("sinks")}), true, defaultSink) + ControlDeck::parseDevices(pactl({QStringLiteral("list"), QStringLiteral("sources")}), false, defaultSource))
    {
        const QString key = QStringLiteral("device:") + device.id;

        // Una salida se mide por su monitor; una entrada, por sí misma.
        ensure(key, {QStringLiteral("-d"), device.output ? device.id + QStringLiteral(".monitor") : device.id});

        if (meters_.contains(key))
        {
            devices.append(QJsonObject{{"id", device.id}, {"peak", std::round(meters_[key].peak * 10000) / 10000}});
            meters_[key].peak = 0;
        }
    }

    // Una aplicación es el mayor pico de sus flujos.
    QHash<QString, double> apps;

    for (const AppAudio::Stream &stream : AppAudio::streams())
    {
        const QString key = QStringLiteral("stream:") + QString::number(stream.index);

        ensure(key, {QStringLiteral("-d"), defaultSink + QStringLiteral(".monitor"), QStringLiteral("--monitor-stream=%1").arg(stream.index)});

        const QString id = QStringLiteral("application:") + ControlDeck::key(stream);

        apps[id] = qMax(apps.value(id), meters_.contains(key) ? meters_[key].peak : 0.0);

        if (meters_.contains(key))
            meters_[key].peak = 0;
    }

    for (auto it = apps.constBegin(); it != apps.constEnd(); ++it)
        sessions.append(QJsonObject{{"id", it.key()}, {"peak", std::round(it.value() * 10000) / 10000}});

    return QJsonObject{{"devices", devices}, {"sessions", sessions}};
}

LevelMeters::LevelMeters(QObject *parent)
    : QObject(parent)
{
    timer_.setInterval(1000);

    connect(&timer_, &QTimer::timeout, this, &LevelMeters::tick);
}

void LevelMeters::ensure(const QString &key, const QStringList &arguments)
{
    if (meters_.contains(key) || meters_.size() >= MaxMeters)
        return;

    const QString parec = QStandardPaths::findExecutable(QStringLiteral("parec"));

    if (parec.isEmpty())
        return;

    auto *process = new QProcess(this);

    meters_[key].process = process;

    connect(process, &QProcess::readyReadStandardOutput, this, [this, key, process] {
        const QByteArray data = process->readAllStandardOutput();

        if (!meters_.contains(key) || meters_[key].process != process)
            return;

        Meter &meter = meters_[key];

        meter.peak = qMax(meter.peak, peakOf(data, meter.carry));
    });
    // Un medidor que termina (el flujo acabó, el dispositivo se fue) se quita: la siguiente lectura lo vuelve a crear si sigue existiendo.
    connect(process, &QProcess::finished, this, [this, key, process] {
        if (meters_.contains(key) && meters_[key].process == process)
            meters_.remove(key);

        process->deleteLater();
    });
    process->setProcessChannelMode(QProcess::SeparateChannels);
    process->start(parec, QStringList{QStringLiteral("--format=float32le"), QStringLiteral("--rate=%1").arg(Rate), QStringLiteral("--channels=1"), QStringLiteral("--latency-msec=20")} + arguments);
}

void LevelMeters::stopAll()
{
    timer_.stop();

    const QList<QString> keys = meters_.keys();

    for (const QString &key : keys)
    {
        QProcess *process = meters_[key].process;

        meters_.remove(key);
        process->disconnect(this);
        process->kill();
        process->waitForFinished(300);
        process->deleteLater();
    }
}

void LevelMeters::tick()
{
    if (now() - lastRead_ > IdleMs)
        stopAll();
}
