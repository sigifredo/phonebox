

// own
#include <AppPaths.hpp>
#include <AudioEqualizer.hpp>
#include <ToolRunner.hpp>

// qt
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>

// std
#include <cmath>

namespace
{
    const QString SinkName = QStringLiteral("phonebox_eq_sink");
    const QString OutputName = QStringLiteral("phonebox_eq_out");

    // Unos 1,41 de Q es casi una octava: las bandas vecinas se solapan en una curva suave.
    constexpr double Q = 1.41;
    constexpr int CheckEveryMs = 4000;
    constexpr int StartupMs = 3000;
    constexpr int StopWaitMs = 2000;

    QString configPath() { return QDir(AppPaths::localDir()).filePath(QStringLiteral("equalizer.conf")); }

    QString statePath() { return QDir(AppPaths::localDir()).filePath(QStringLiteral("equalizer.json")); }

    QString run(const QString &tool, const QStringList &args, bool *ok = nullptr, int timeoutMs = 3000)
    {
        QByteArray out;
        const bool good = ToolRunner::run(tool, args, &out, timeoutMs);

        if (ok != nullptr)
            *ok = good;

        return QString::fromUtf8(out);
    }

    QString number(double value) { return QString::number(value, 'f', 1); }
} // namespace

QString AudioEqualizer::buildConfig(const QList<double> &gains, const QString &target)
{
    QStringList nodes;
    QStringList links;

    for (const char *side : {"L", "R"})
        for (int i = 0; i < freqs().size(); ++i)
        {
            nodes.append(QStringLiteral("{ type = builtin name = eq%1%2 label = bq_peaking control = { \"Freq\" = %3 \"Q\" = %4 \"Gain\" = %5 } }").arg(QLatin1String(side)).arg(i).arg(freqs()[i]).arg(Q, 0, 'f', 2).arg(number(gains.value(i))));

            if (i > 0)
                links.append(QStringLiteral("{ output = \"eq%1%2:Out\" input = \"eq%1%3:In\" }").arg(QLatin1String(side)).arg(i - 1).arg(i));
        }

    QString escaped = target;

    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""));

    const QString targetProp = target.isEmpty() ? QString() : QStringLiteral(" target.object = \"%1\"").arg(escaped);

    return QStringLiteral(R"(# Written by PhoneBox for its Equalizer widget; it is rewritten whenever the equalizer starts.
context.properties = { log.level = 0 }
context.spa-libs = {
    audio.convert.* = audioconvert/libspa-audioconvert
    support.*       = support/libspa-support
}
context.modules = [
    { name = libpipewire-module-rt args = { } flags = [ ifexists nofail ] }
    { name = libpipewire-module-protocol-native }
    { name = libpipewire-module-client-node }
    { name = libpipewire-module-adapter }
    { name = libpipewire-module-filter-chain
      args = {
        node.description = "PhoneBox EQ"
        media.name = "PhoneBox EQ"
        filter.graph = {
            nodes = [
                %1
            ]
            links = [
                %2
            ]
            inputs  = [ "eqL0:In" "eqR0:In" ]
            outputs = [ "eqL%3:Out" "eqR%3:Out" ]
        }
        audio.channels = 2
        audio.position = [ FL FR ]
        capture.props  = { node.name = "%4" media.class = Audio/Sink }
        playback.props = { node.name = "%5" node.passive = true%6 }
      }
    }
]
)")
        .arg(nodes.join(QStringLiteral("\n                ")), links.join(QStringLiteral("\n                ")))
        .arg(freqs().size() - 1)
        .arg(SinkName, OutputName, targetProp);
}

double AudioEqualizer::clamp(double gain)
{
    if (!std::isfinite(gain))
        return 0;

    return std::round(qBound(-Limit, gain, Limit) / Step) * Step;
}

bool AudioEqualizer::commandLineIsOurs(const QByteArray &cmdline, const QString &path)
{
    QStringList args;

    for (const QByteArray &part : cmdline.split('\0'))
        if (!part.isEmpty())
            args.append(QString::fromUtf8(part));

    if (args.size() < 3 || QFileInfo(args[0]).fileName() != QLatin1String("pipewire"))
        return false;

    for (int i = 1; i + 1 < args.size(); ++i)
        if (args[i] == QLatin1String("-c") && args[i + 1] == path)
            return true;

    return false;
}

bool AudioEqualizer::disable()
{
    if (!supported())
        return false;

    if (!previousOutput_.isEmpty())
    {
        bool ok = false;

        run(QStringLiteral("pactl"), {QStringLiteral("set-default-sink"), previousOutput_}, &ok);

        if (!ok)
        {
            // Una salida que está pero no se pudo elegir deja el ecualizador puesto, para reintentar; una desenchufada no se puede restaurar.
            const QString list = run(QStringLiteral("pactl"), {QStringLiteral("list"), QStringLiteral("short"), QStringLiteral("sinks")});
            bool exists = list.isEmpty();

            for (const QString &line : list.split(QLatin1Char('\n')))
                exists = exists || line.split(QLatin1Char('\t')).value(1) == previousOutput_;

            if (exists)
                return false;
        }

        previousOutput_.clear();
    }

    if (pid_ > 0)
    {
        QFile file(QStringLiteral("/proc/%1/cmdline").arg(pid_));

        if (file.open(QIODevice::ReadOnly) && commandLineIsOurs(file.readAll(), configPath()))
            stop(pid_, pidStart_);
    }

    wanted_ = false;
    pid_ = 0;
    pidStart_ = -1;
    nodeId_ = -1;
    enabled_ = false;
    checkedAt_ = QDateTime::currentMSecsSinceEpoch();
    persist();

    return true;
}

bool AudioEqualizer::enable()
{
    if (!supported())
        return false;

    bool started = false;

    if (!findNode())
    {
        // La reproducción se fija a una salida real: sin una, el gestor de sesiones podría llevarla al propio ecualizador y realimentarlo.
        const QString current = run(QStringLiteral("pactl"), {QStringLiteral("get-default-sink")}).trimmed();
        const QString target = !current.isEmpty() && current != SinkName ? current : previousOutput_;

        if (target.isEmpty())
            return false;

        previousOutput_ = target;

        if (!startChain())
            return false;

        started = true;
    }

    bool ok = false;

    run(QStringLiteral("pactl"), {QStringLiteral("set-default-sink"), SinkName}, &ok);

    if (!ok)
    {
        // La salida no cambió: nada suena por el ecualizador, así que este arranque no ocurrió.
        if (started && pid_ > 0)
        {
            stop(pid_, pidStart_);
            pid_ = 0;
            pidStart_ = -1;
            nodeId_ = -1;
            persist();
        }

        return false;
    }

    wanted_ = true;
    enabled_ = true;
    checkedAt_ = QDateTime::currentMSecsSinceEpoch();
    persist();

    return applyGains();
}

const QList<int> &AudioEqualizer::freqs()
{
    static const QList<int> list{31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};

    return list;
}

AudioEqualizer &AudioEqualizer::instance()
{
    static AudioEqualizer equalizer;

    return equalizer;
}

QJsonObject AudioEqualizer::json()
{
    QJsonArray freqsOut;
    QJsonArray gainsOut;

    for (const int freq : freqs())
        freqsOut.append(freq);

    for (const double gain : gains_)
        gainsOut.append(gain);

    if (!supported())
        return QJsonObject{{"available", false}, {"enabled", false}, {"error", QStringLiteral("The equalizer needs PipeWire (pipewire, pw-cli, pw-dump and pactl)")}, {"freqs", freqsOut}, {"gains", gainsOut}, {"limit", Limit}};

    // Mirar el servidor de sonido cuesta unos milisegundos: solo cada 4 s.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (now - checkedAt_ >= CheckEveryMs || now < checkedAt_)
    {
        enabled_ = findNode();
        checkedAt_ = now;
    }

    return QJsonObject{{"available", true}, {"enabled", enabled_}, {"error", QJsonValue(QJsonValue::Null)}, {"freqs", freqsOut}, {"gains", gainsOut}, {"limit", Limit}};
}

int AudioEqualizer::nodeIdIn(const QByteArray &pwDump)
{
    for (const QJsonValue &value : QJsonDocument::fromJson(pwDump).array())
    {
        const QJsonObject item = value.toObject();

        if (item.value(QStringLiteral("type")).toString() == QLatin1String("PipeWire:Interface:Node") && item.value(QStringLiteral("info")).toObject().value(QStringLiteral("props")).toObject().value(QStringLiteral("node.name")).toString() == SinkName)
            return item.value(QStringLiteral("id")).toInt(-1);
    }

    return -1;
}

QString AudioEqualizer::paramsFor(const QList<double> &gains)
{
    QString text = QStringLiteral("{ params = [");

    for (const char *side : {"L", "R"})
        for (int i = 0; i < gains.size(); ++i)
            text += QStringLiteral(" \"eq%1%2:Gain\" %3").arg(QLatin1String(side)).arg(i).arg(number(gains[i]));

    return text + QStringLiteral(" ] }");
}

bool AudioEqualizer::reset()
{
    if (!supported())
        return false;

    gains_ = QList<double>(Bands, 0.0);
    persist();

    return !findNode() || applyGains();
}

void AudioEqualizer::restoreIfWanted()
{
    if (wanted_ && supported() && !findNode())
        enable();
}

bool AudioEqualizer::setBand(int band, double gain)
{
    if (band < 0 || band >= Bands || !std::isfinite(gain) || !supported())
        return false;

    gains_[band] = clamp(gain);
    persist();

    return !findNode() || applyGains();
}

qint64 AudioEqualizer::startTicksIn(const QByteArray &stat)
{
    const qsizetype close = stat.lastIndexOf(')');

    if (close < 0 || close + 2 > stat.size())
        return -1;

    const QList<QByteArray> fields = stat.mid(close + 2).split(' ');
    bool ok = false;
    const qint64 ticks = fields.size() > 19 ? fields[19].toLongLong(&ok) : 0;

    return ok ? ticks : -1;
}

bool AudioEqualizer::supported()
{
#if defined(Q_OS_LINUX)
    for (const char *tool : {"pipewire", "pw-cli", "pw-dump", "pactl"})
        if (QStandardPaths::findExecutable(QLatin1String(tool)).isEmpty())
            return false;

    return true;
#else
    return false;
#endif
}

AudioEqualizer::AudioEqualizer()
    : gains_(Bands, 0.0)
{
    load();
}

bool AudioEqualizer::applyGains()
{
    if (nodeId_ < 0)
        return false;

    bool ok = false;

    run(QStringLiteral("pw-cli"), {QStringLiteral("s"), QString::number(nodeId_), QStringLiteral("Props"), paramsFor(gains_)}, &ok);

    return ok;
}

bool AudioEqualizer::findNode()
{
    bool ok = false;
    const QString dump = run(QStringLiteral("pw-dump"), {}, &ok);

    nodeId_ = ok ? nodeIdIn(dump.toUtf8()) : -1;

    return nodeId_ >= 0;
}

void AudioEqualizer::load()
{
    QFile file(statePath());

    if (!file.open(QIODevice::ReadOnly))
        return;

    const QJsonObject saved = QJsonDocument::fromJson(file.readAll()).object();
    const QJsonArray gains = saved.value(QStringLiteral("gains")).toArray();

    if (gains.size() != Bands)
        return;

    for (int i = 0; i < Bands; ++i)
        gains_[i] = clamp(gains[i].toDouble());

    wanted_ = saved.value(QStringLiteral("enabled")).toBool();
    previousOutput_ = saved.value(QStringLiteral("previousOutput")).toString();
    pid_ = saved.value(QStringLiteral("pid")).toInteger();
    pidStart_ = saved.value(QStringLiteral("pidStart")).toInteger(-1);
}

void AudioEqualizer::persist() const
{
    QJsonArray gains;

    for (const double gain : gains_)
        gains.append(gain);

    QDir().mkpath(AppPaths::localDir());
    AppPaths::writePrivate(statePath(), QJsonDocument(QJsonObject{{"enabled", wanted_}, {"gains", gains}, {"previousOutput", previousOutput_.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(previousOutput_)}, {"pid", pid_ > 0 ? QJsonValue(pid_) : QJsonValue(QJsonValue::Null)}, {"pidStart", pidStart_ >= 0 ? QJsonValue(pidStart_) : QJsonValue(QJsonValue::Null)}}).toJson(QJsonDocument::Compact));
}

bool AudioEqualizer::startChain()
{
    QDir().mkpath(AppPaths::localDir());

    if (!AppPaths::writePrivate(configPath(), buildConfig(gains_, previousOutput_).toUtf8()))
        return false;

    // Un proceso viejo nuestro que sigue vivo pero sin nodo (una cadena caída) se reemplaza.
    if (pid_ > 0)
    {
        QFile file(QStringLiteral("/proc/%1/cmdline").arg(pid_));

        if (file.open(QIODevice::ReadOnly) && commandLineIsOurs(file.readAll(), configPath()))
            stop(pid_, pidStart_);
    }

    const QString program = QStandardPaths::findExecutable(QStringLiteral("pipewire"));
    qint64 pid = 0;

    // Suelto del agente: la cadena sigue si el agente se cierra, y se reconoce al volver.
    if (program.isEmpty() || !QProcess::startDetached(program, {QStringLiteral("-c"), configPath()}, QDir::rootPath(), &pid))
        return false;

    pid_ = pid;

    QFile stat(QStringLiteral("/proc/%1/stat").arg(pid));

    pidStart_ = stat.open(QIODevice::ReadOnly) ? startTicksIn(stat.readAll()) : -1;
    persist();

    QElapsedTimer clock;

    clock.start();

    while (clock.elapsed() < StartupMs)
    {
        if (findNode())
            return true;

        QThread::msleep(100);
    }

    stop(pid, pidStart_);
    pid_ = 0;
    pidStart_ = -1;
    nodeId_ = -1;
    persist();

    return false;
}

void AudioEqualizer::stop(qint64 pid, qint64 start)
{
    Q_UNUSED(start)

    QProcess::execute(QStringLiteral("kill"), {QString::number(pid)});

    QElapsedTimer clock;

    clock.start();

    while (clock.elapsed() < StopWaitMs)
    {
        QFile file(QStringLiteral("/proc/%1/cmdline").arg(pid));

        if (!file.open(QIODevice::ReadOnly) || !commandLineIsOurs(file.readAll(), configPath()))
            return;

        QThread::msleep(25);
    }
}
