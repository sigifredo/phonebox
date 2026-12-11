

// own
#include <AudioEqualizer.hpp>
#include <ControlDeck.hpp>
#include <DeckActions.hpp>
#include <LevelMeters.hpp>
#include <Mpris.hpp>
#include <Shortcuts.hpp>
#include <SleepTimer.hpp>
#include <ToolRunner.hpp>

// qt
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QMap>
#include <QRegularExpression>
#include <QtGlobal>
#include <QUuid>

// std
#include <limits>

namespace
{
    QString pactl(const QStringList &args)
    {
        QByteArray out;

        return ToolRunner::run(QStringLiteral("pactl"), args, &out) ? QString::fromUtf8(out) : QString();
    }

    QJsonObject result(bool ok, const QString &error = {})
    {
        QJsonObject out{{"ok", ok}};

        if (!error.isEmpty())
            out[QStringLiteral("error")] = error;

        return out;
    }
} // namespace

QJsonArray ControlDeck::applications(const QList<AppAudio::Stream> &streams)
{
    // El orden de aparición se conserva: el mezclador no baila al cambiar el volumen.
    QStringList order;
    QMap<QString, QList<AppAudio::Stream>> groups;

    for (const AppAudio::Stream &stream : streams)
    {
        const QString id = key(stream);

        if (id.isEmpty())
            continue;

        if (!groups.contains(id))
            order.append(id);

        groups[id].append(stream);
    }

    QJsonArray out;

    for (const QString &id : order)
    {
        const QList<AppAudio::Stream> &group = groups[id];
        bool allMuted = true;
        int volume = 0;

        for (const AppAudio::Stream &stream : group)
        {
            allMuted = allMuted && stream.muted;
            volume = qMax(volume, stream.volume);
        }

        out.append(QJsonObject{{"id", QStringLiteral("application:") + id}, {"name", group.first().name.isEmpty() ? id : group.first().name}, {"pid", 0}, {"deviceId", QString()}, {"volume", volume}, {"muted", allMuted}, {"peak", 0.0}, {"processName", group.first().binary}, {"active", true}});
    }

    return out;
}

QJsonObject ControlDeck::command(const QString &kind, const QString &id, const QString &op, int value, int muted, const QJsonObject &config, const QString &lease)
{
    if (id.size() > 2048)
        return result(false, QStringLiteral("Invalid control request"));

    if (kind == QLatin1String("media"))
        return mediaCommand(id, op, value);

    if (kind == QLatin1String("action"))
        return DeckActions::instance().act(config, id, op, value);

    if (kind == QLatin1String("sound-stop"))
    {
        DeckActions::instance().stopSound(id);

        return result(true);
    }

    if (kind == QLatin1String("lock") || kind == QLatin1String("monitor-off") || kind == QLatin1String("panic") || kind == QLatin1String("power") || kind == QLatin1String("power-arm"))
        return systemCommand(kind, id, lease, config);

    if (kind == QLatin1String("equalizer"))
        return equalizerCommand(id, op, value, config);

    if (kind == QLatin1String("sleep"))
    {
        bool known = false;

        for (const Mpris::Candidate &candidate : Mpris::readAll())
            known = known || candidate.media.player == id;

        if (value > 0 && !known)
            return result(false, QStringLiteral("Select an active media player"));

        SleepTimer::instance().set(id, value);

        return result(true);
    }

    if (value < 0 && muted < 0)
        return result(false, QStringLiteral("Choose a volume or mute state"));

    if (value > 100)
        return result(false, QStringLiteral("Choose a valid volume"));

    if (kind == QLatin1String("session"))
    {
        if (!id.startsWith(QStringLiteral("application:")))
            return result(false, QStringLiteral("Application audio session ended"));

        const QString wanted = id.mid(QStringLiteral("application:").size());
        QList<AppAudio::Stream> mine;

        for (const AppAudio::Stream &stream : AppAudio::streams())
            if (key(stream) == wanted)
                mine.append(stream);

        if (mine.isEmpty())
            return result(false, QStringLiteral("Application audio session ended"));

        // Subir el volumen de una aplicación silenciada la deja de silenciar.
        return AppAudio::apply(mine, value, muted >= 0 ? muted : (value > 0 ? 0 : -1)) ? result(true) : result(false, QStringLiteral("Audio control failed"));
    }

    if (kind == QLatin1String("device"))
    {
        const QString defaultSink = pactl({QStringLiteral("get-default-sink")}).trimmed();
        const QString defaultSource = pactl({QStringLiteral("get-default-source")}).trimmed();
        bool output = true;
        bool found = false;

        for (const Device &device : parseDevices(pactl({QStringLiteral("list"), QStringLiteral("sinks")}), true, defaultSink) + parseDevices(pactl({QStringLiteral("list"), QStringLiteral("sources")}), false, defaultSource))
            if (device.id == id)
            {
                found = true;
                output = device.output;
            }

        if (!found)
            return result(false, QStringLiteral("Audio device is unavailable"));

        const QString what = output ? QStringLiteral("sink") : QStringLiteral("source");
        bool ok = false;

        if (value >= 0)
            ok = ToolRunner::run(QStringLiteral("pactl"), {QStringLiteral("set-%1-volume").arg(what), id, QStringLiteral("%1%").arg(value)}) || ok;

        if (muted >= 0)
            ok = ToolRunner::run(QStringLiteral("pactl"), {QStringLiteral("set-%1-mute").arg(what), id, QString::number(muted)}) || ok;

        return ok ? result(true) : result(false, QStringLiteral("Audio control failed"));
    }

    return result(false, QStringLiteral("Unknown control"));
}

QJsonObject ControlDeck::equalizerCommand(const QString &id, const QString &op, int value, const QJsonObject &config)
{
    bool shown = false;

    for (const QJsonValue &page : config.value(QStringLiteral("pages")).toArray())
        if (page.toObject().value(QStringLiteral("enabled")).toBool(true))
            for (const QJsonValue &widget : page.toObject().value(QStringLiteral("widgets")).toArray())
                shown = shown || (widget.toObject().value(QStringLiteral("type")).toString() == QLatin1String("equalizer") && widget.toObject().value(QStringLiteral("options")).toObject().value(QStringLiteral("control")).toBool());

    // Apagarlo siempre se puede; encenderlo o moverlo, solo si el widget lo permite.
    if (op != QLatin1String("off") && !shown)
        return result(false, QStringLiteral("Allow the phone to control the equalizer in the Equalizer widget's settings first"));

    AudioEqualizer &eq = AudioEqualizer::instance();
    bool ok = false;

    // band: id es la banda y value su ganancia en décimas de dB; on, off y reset no llevan valor.
    if (op == QLatin1String("band"))
    {
        bool isBand = false;
        const int band = id.toInt(&isBand);

        ok = isBand && value != std::numeric_limits<int>::min() && value >= -120 && value <= 120 && eq.setBand(band, value / 10.0);
    }
    else if (op == QLatin1String("reset"))
        ok = eq.reset();
    else if (op == QLatin1String("on"))
        ok = eq.enable();
    else if (op == QLatin1String("off"))
        ok = eq.disable();

    return ok ? result(true) : result(false, QStringLiteral("This control is unavailable on the selected device"));
}

QString ControlDeck::key(const AppAudio::Stream &stream) { return (stream.binary.isEmpty() ? stream.name : stream.binary).trimmed().toLower(); }

QJsonObject ControlDeck::levels(const QJsonObject &config) { return LevelMeters::instance().read(config); }

QJsonObject ControlDeck::mediaCommand(const QString &id, const QString &op, int value)
{
    QString service;

    for (const Mpris::Candidate &candidate : Mpris::readAll())
        if (candidate.media.player == id)
            service = candidate.service;

    if (service.isEmpty())
        return result(false, QStringLiteral("Select an active media player"));

    bool ok = false;

    if (op == QLatin1String("playpause"))
        ok = Mpris::call(service, QStringLiteral("PlayPause"));
    else if (op == QLatin1String("next"))
        ok = Mpris::call(service, QStringLiteral("Next"));
    else if (op == QLatin1String("prev"))
        ok = Mpris::call(service, QStringLiteral("Previous"));
    else if (op == QLatin1String("seek") && value >= 0)
        ok = Mpris::seek(service, value);
    else if (op == QLatin1String("shuffle"))
        ok = Mpris::setShuffle(service, value != 0);
    else if (op == QLatin1String("repeat"))
        ok = Mpris::setLoop(service, value == 1 ? QStringLiteral("Track") : (value == 2 ? QStringLiteral("Playlist") : QStringLiteral("None")));
    else
        return result(false, QStringLiteral("Unknown media control"));

    return ok ? result(true) : result(false, QStringLiteral("Media control failed"));
}

QJsonArray ControlDeck::mediaPlayers()
{
    QJsonArray out;

    for (const Mpris::Candidate &candidate : Mpris::readAll())
    {
        const MediaControl::Snapshot &media = candidate.media;
        const QString repeat = media.repeat == QLatin1String("Playlist") ? QStringLiteral("List") : media.repeat;

        out.append(QJsonObject{{"id", media.player}, {"name", media.app}, {"title", media.title}, {"playing", media.playing}, {"position", static_cast<double>(media.posMs)}, {"duration", static_cast<double>(media.durMs)}, {"canSeek", media.canSeek}, {"canShuffle", media.canShuffle}, {"canRepeat", media.canRepeat}, {"shuffle", media.shuffle}, {"repeat", repeat}});
    }

    return out;
}

QList<ControlDeck::Device> ControlDeck::parseDevices(const QString &text, bool output, const QString &defaultName)
{
    static const QRegularExpression header(QStringLiteral("^(?:Sink|Source) #\\d+"));
    static const QRegularExpression percent(QStringLiteral("/\\s*(\\d+)%"));
    QList<Device> out;
    Device current;
    bool open = false;

    const auto close = [&] {
        // Los «monitor» de las salidas son entradas de captura de lo que suena, no micrófonos.
        if (open && !current.id.isEmpty() && !current.id.endsWith(QStringLiteral(".monitor")))
        {
            current.isDefault = current.id == defaultName;
            out.append(current);
        }
    };

    for (const QString &line : text.split(QLatin1Char('\n')))
    {
        if (header.match(line).hasMatch())
        {
            close();

            current = Device();
            current.output = output;
            open = true;

            continue;
        }

        const QString trimmed = line.trimmed();

        if (!open)
            continue;

        if (trimmed.startsWith(QStringLiteral("Name:")))
            current.id = trimmed.mid(5).trimmed();
        else if (trimmed.startsWith(QStringLiteral("Description:")))
            current.name = trimmed.mid(12).trimmed();
        else if (trimmed.startsWith(QStringLiteral("Mute:")))
            current.muted = trimmed.contains(QStringLiteral("yes"));
        else if (trimmed.startsWith(QStringLiteral("Volume:")))
        {
            QRegularExpressionMatchIterator all = percent.globalMatch(trimmed);
            int channels = 0;

            while (all.hasNext())
            {
                const QRegularExpressionMatch match = all.next();

                if (channels == 0)
                    current.volume = match.captured(1).toInt();

                ++channels;
            }

            current.channels = qMax(1, channels);
        }
    }

    close();

    return out;
}

QJsonObject ControlDeck::state(const QJsonObject &config)
{
    const QString defaultSink = pactl({QStringLiteral("get-default-sink")}).trimmed();
    const QString defaultSource = pactl({QStringLiteral("get-default-source")}).trimmed();
    const QString sinks = pactl({QStringLiteral("list"), QStringLiteral("sinks")});
    const bool available = !sinks.isEmpty();
    QJsonArray devices;

    for (const Device &device : parseDevices(sinks, true, defaultSink) + parseDevices(pactl({QStringLiteral("list"), QStringLiteral("sources")}), false, defaultSource))
        devices.append(QJsonObject{{"id", device.id}, {"name", device.name.isEmpty() ? device.id : device.name}, {"direction", device.output ? QStringLiteral("output") : QStringLiteral("input")}, {"default", device.isDefault}, {"volume", device.volume}, {"muted", device.muted}, {"peak", 0.0}, {"channels", device.channels}, {"canControl", true}});

    QJsonObject audio{{"available", available}, {"devices", devices}, {"sessions", applications(AppAudio::streams())}};

    if (!available)
        audio[QStringLiteral("error")] = QStringLiteral("Audio is unavailable on this computer");

    return QJsonObject{{"platform", QStringLiteral("linux")}, {"audio", audio}, {"media", mediaPlayers()}, {"monitors", QJsonArray()}, {"powerPlans", QJsonArray()}, {"midi", QJsonArray()}, {"hardwareLoading", false}, {"actions", DeckActions::instance().describe(config)}, {"shortcuts", DeckActions::shortcuts(config)}, {"profiles", QJsonArray()}, {"allowListening", false}, {"allowPower", config.value(QStringLiteral("controls")).toObject().value(QStringLiteral("allowPower")).toBool()}, {"ducking", false}, {"micsToUnmute", QJsonArray()}, {"equalizer", AudioEqualizer::instance().json()}, {"sleep", SleepTimer::instance().json()}};
}

QJsonObject ControlDeck::systemCommand(const QString &kind, const QString &id, const QString &lease, const QJsonObject &config)
{
    if (kind == QLatin1String("lock") || kind == QLatin1String("monitor-off"))
        return Shortcuts::run(QJsonObject{{"shortcuts", QJsonArray{QJsonObject{{"id", kind}, {"cmd", QStringLiteral("builtin:") + kind}, {"label", kind}}}}}, kind).isEmpty() ? result(true) : result(false, QStringLiteral("This control is unavailable on the selected device"));

    if (kind == QLatin1String("panic"))
    {
        // Silencia todo lo que se puede: salidas y entradas.
        const QString defaultSink = pactl({QStringLiteral("get-default-sink")}).trimmed();
        const QString defaultSource = pactl({QStringLiteral("get-default-source")}).trimmed();
        const QList<Device> devices = parseDevices(pactl({QStringLiteral("list"), QStringLiteral("sinks")}), true, defaultSink) + parseDevices(pactl({QStringLiteral("list"), QStringLiteral("sources")}), false, defaultSource);
        bool ok = !devices.isEmpty();

        for (const Device &device : devices)
            ok = ToolRunner::run(QStringLiteral("pactl"), {QStringLiteral("set-%1-mute").arg(device.output ? QStringLiteral("sink") : QStringLiteral("source")), device.id, QStringLiteral("1")}) && ok;

        return ok ? result(true) : result(false, devices.isEmpty() ? QStringLiteral("Audio is unavailable") : QStringLiteral("This control is unavailable on the selected device"));
    }

    // power-arm y power: apagar, reiniciar o suspender pide dos pasos (armar y, entre 1,5 y 6 s después, confirmar con el código recibido).
    const QString name = id;
    const bool known = name == QLatin1String("sleep") || name == QLatin1String("restart") || name == QLatin1String("shutdown") || name == QLatin1String("hibernate");
    const QJsonObject controls = config.value(QStringLiteral("controls")).toObject();

    if (!controls.value(QStringLiteral("allowPower")).toBool() || !known)
        return result(false, QStringLiteral("Enable power controls in desktop settings"));

    if (name == QLatin1String("hibernate"))
    {
        bool shown = false;

        for (const QJsonValue &page : config.value(QStringLiteral("pages")).toArray())
            if (page.toObject().value(QStringLiteral("enabled")).toBool(true))
                for (const QJsonValue &widget : page.toObject().value(QStringLiteral("widgets")).toArray())
                    shown = shown || (widget.toObject().value(QStringLiteral("type")).toString() == QLatin1String("power-controls") && widget.toObject().value(QStringLiteral("options")).toObject().value(QStringLiteral("showHibernate")).toBool());

        if (!shown)
            return result(false, QStringLiteral("Enable Hibernate in the Power controls widget settings first"));
    }

    static QHash<QString, QPair<QString, qint64>> pending;
    const qint64 at = QDateTime::currentMSecsSinceEpoch();

    for (auto it = pending.begin(); it != pending.end();)
    {
        if (at - it.value().second > 6000)
            it = pending.erase(it);
        else
            ++it;
    }

    if (kind == QLatin1String("power-arm"))
    {
        if (pending.size() >= 64)
            return result(false, QStringLiteral("Too many pending confirmations"));

        const QString nonce = QUuid::createUuid().toString(QUuid::Id128);

        pending.insert(nonce, {name, at});

        QJsonObject out = result(true);

        out[QStringLiteral("lease")] = nonce;

        return out;
    }

    const auto found = pending.constFind(lease);

    if (lease.isEmpty() || found == pending.constEnd() || found.value().first != name || at - found.value().second < 1500)
        return result(false, QStringLiteral("Hold the power button to confirm"));

    pending.remove(lease);

    const QString verb = name == QLatin1String("sleep") ? QStringLiteral("suspend") : (name == QLatin1String("restart") ? QStringLiteral("reboot") : (name == QLatin1String("shutdown") ? QStringLiteral("poweroff") : QStringLiteral("hibernate")));

    if (ToolRunner::run(QStringLiteral("systemctl"), {verb}, nullptr, 5000))
        return result(true);

    return name == QLatin1String("hibernate") ? result(false, QStringLiteral("Hibernation is disabled or not supported on this device")) : result(false, QStringLiteral("This control is unavailable on the selected device"));
}
