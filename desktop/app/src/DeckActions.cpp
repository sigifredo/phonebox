

// own
#include <AppAudio.hpp>
#include <DeckActions.hpp>
#include <KeySender.hpp>
#include <Mpris.hpp>
#include <Shortcuts.hpp>
#include <ToolRunner.hpp>

// qt
#include <QDir>
#include <QHostAddress>
#include <QStandardPaths>
#include <QUdpSocket>
#include <QUrl>

namespace
{
    constexpr int MaxOutput = 65536;

    QJsonObject find(const QJsonObject &config, const QString &id)
    {
        for (const QJsonValue &value : config.value(QStringLiteral("controls")).toObject().value(QStringLiteral("actions")).toArray())
            if (value.toObject().value(QStringLiteral("id")).toString() == id)
                return value.toObject();

        return {};
    }

    QJsonObject shortcut(const QJsonObject &config, const QString &id)
    {
        for (const QJsonValue &value : config.value(QStringLiteral("shortcuts")).toArray())
            if (value.toObject().value(QStringLiteral("id")).toString() == id)
                return value.toObject();

        return {};
    }

    bool isShortcutKind(const QString &kind) { return kind == QLatin1String("shortcut") || kind == QLatin1String("macro") || kind == QLatin1String("snippet") || kind == QLatin1String("meeting") || kind == QLatin1String("discord") || kind == QLatin1String("project") || kind == QLatin1String("app") || kind == QLatin1String("focus"); }
} // namespace

QJsonObject DeckActions::act(const QJsonObject &config, const QString &id, const QString &op, int value)
{
    if (id.startsWith(QStringLiteral("shortcut:")))
    {
        const QString error = Shortcuts::run(config, id.mid(9));

        return error.isEmpty() ? result(true) : result(false, QStringLiteral("Configured shortcut failed"));
    }

    const QJsonObject action = find(config, id);

    if (action.isEmpty())
        return result(false, QStringLiteral("Choose a configured control in desktop settings"));

    const QString kind = action.value(QStringLiteral("kind")).toString();
    const bool stopping = op == QLatin1String("stop");

    if (!action.value(QStringLiteral("enabled")).toBool(true) && !(stopping && (kind == QLatin1String("task") || kind == QLatin1String("server") || kind == QLatin1String("sound") || kind == QLatin1String("radio"))))
        return result(false, QStringLiteral("Control is disabled"));

    const QString target = action.value(QStringLiteral("target")).toString();

    if (kind == QLatin1String("task") || kind == QLatin1String("server"))
        return startTask(config, action, stopping);

    if (isShortcutKind(kind))
    {
        const QString error = Shortcuts::run(config, target);

        return error.isEmpty() ? result(true) : result(false, QStringLiteral("Configured shortcut failed"));
    }

    if (kind == QLatin1String("keys"))
        return KeySender::sendKeys(target).isEmpty() ? result(true) : result(false, QStringLiteral("The computer refused the keys"));

    if (kind == QLatin1String("text"))
        return KeySender::typeText(target).isEmpty() ? result(true) : result(false, QStringLiteral("The computer refused the typing"));

    if (kind == QLatin1String("sound") || kind == QLatin1String("radio"))
    {
        const QString key = action.value(QStringLiteral("id")).toString();

        // Tocar una radio que suena la para; un sonido que suena se vuelve a lanzar.
        if (stopping || (op == QLatin1String("toggle") && kind == QLatin1String("radio") && sounds_.contains(key)))
        {
            stopSound(key);

            return result(true);
        }

        if (kind == QLatin1String("radio"))
        {
            // Solo suena una radio a la vez, y la música del navegador se pausa.
            for (const QString &other : sounds_.keys())
                if (find(config, other).value(QStringLiteral("kind")).toString() == QLatin1String("radio"))
                    stopSound(other);

            for (const Mpris::Candidate &candidate : Mpris::readAll())
                if (candidate.media.playing)
                    Mpris::call(candidate.service, QStringLiteral("Pause"));
        }

        return play(action, kind == QLatin1String("radio"));
    }

    if (kind == QLatin1String("osc"))
        return sendOsc(action, value >= 0 ? value : action.value(QStringLiteral("value")).toInt());

    if (kind == QLatin1String("audio-route"))
        return moveAudio(action);

    return result(false, QStringLiteral("Integration is unavailable or requires setup on the computer"));
}

QJsonArray DeckActions::describe(const QJsonObject &config)
{
    QJsonArray out;

    for (const QJsonValue &value : config.value(QStringLiteral("controls")).toObject().value(QStringLiteral("actions")).toArray())
    {
        const QJsonObject action = value.toObject();

        if (!action.value(QStringLiteral("enabled")).toBool(true))
            continue;

        const QString kind = action.value(QStringLiteral("kind")).toString();
        const QString id = action.value(QStringLiteral("id")).toString();
        QString state;
        bool available = true;

        if (kind == QLatin1String("task") || kind == QLatin1String("server"))
        {
            state = jobs_.contains(id) ? jobs_[id].state : QStringLiteral("Not started");
        }
        else if (kind == QLatin1String("sound") || kind == QLatin1String("radio"))
        {
            available = !player(kind == QLatin1String("radio")).isEmpty();
            state = available ? (sounds_.contains(id) ? QStringLiteral("Playing") : QStringLiteral("Stopped")) : QStringLiteral("Install ffplay, mpv, or vlc");
        }
        else if (kind == QLatin1String("app") || kind == QLatin1String("project") || kind == QLatin1String("shortcut") || kind == QLatin1String("focus"))
        {
            available = !shortcut(config, action.value(QStringLiteral("target")).toString()).isEmpty();
            state = available ? QStringLiteral("Ready") : QStringLiteral("Shortcut is missing");
        }
        else if (kind == QLatin1String("audio-route"))
        {
            available = !QStandardPaths::findExecutable(QStringLiteral("pactl")).isEmpty();
            state = available ? QString() : QStringLiteral("Needs pactl and a sound server");
        }
        else if (!isShortcutKind(kind) && kind != QLatin1String("keys") && kind != QLatin1String("text") && kind != QLatin1String("osc"))
        {
            available = false;
            state = QStringLiteral("Not available on this computer");
        }

        out.append(QJsonObject{{"id", id}, {"label", action.value(QStringLiteral("label")).toString()}, {"kind", kind}, {"state", state.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(state)}, {"available", available}, {"rev", QJsonValue(QJsonValue::Null)}});
    }

    return out;
}

DeckActions &DeckActions::instance()
{
    static DeckActions actions;

    return actions;
}

QByteArray DeckActions::oscPacket(const QString &address, float value)
{
    if (!address.startsWith(QLatin1Char('/')) || address.size() > 256)
        return {};

    for (const QChar ch : address)
        if (ch.unicode() < 33 || ch.unicode() > 126)
            return {};

    const auto padded = [](const QByteArray &text) {
        QByteArray out = text;

        out.append('\0');

        while (out.size() % 4 != 0)
            out.append('\0');

        return out;
    };
    QByteArray packet = padded(address.toLatin1()) + padded(QByteArrayLiteral(",f"));
    quint32 bits;

    memcpy(&bits, &value, sizeof(bits));

    for (int shift = 24; shift >= 0; shift -= 8)
        packet.append(static_cast<char>((bits >> shift) & 0xff));

    return packet;
}

QStringList DeckActions::playerArguments(const QString &kind, const QString &target, int volume)
{
    const int level = qBound(0, volume, 100);

    if (kind == QLatin1String("ffplay"))
        return {QStringLiteral("-nodisp"), QStringLiteral("-autoexit"), QStringLiteral("-vn"), QStringLiteral("-sn"), QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-volume"), QString::number(level), QStringLiteral("-i"), target};

    if (kind == QLatin1String("mpv"))
        return {QStringLiteral("--no-config"), QStringLiteral("--no-terminal"), QStringLiteral("--no-video"), QStringLiteral("--really-quiet"), QStringLiteral("--volume=%1").arg(level), QStringLiteral("--"), target};

    return {QStringLiteral("--intf"), QStringLiteral("dummy"), QStringLiteral("--no-one-instance"), QStringLiteral("--play-and-exit"), QStringLiteral("--no-video"), QStringLiteral("--quiet"), QStringLiteral("--gain=%1").arg(level / 100.0, 0, 'f', 2), QStringLiteral("--"), target};
}

QJsonObject DeckActions::result(bool ok, const QString &error)
{
    QJsonObject out{{"ok", ok}};

    if (!error.isEmpty())
        out[QStringLiteral("error")] = error;

    return out;
}

QJsonArray DeckActions::shortcuts(const QJsonObject &config)
{
    QJsonArray out;

    for (const QJsonValue &value : config.value(QStringLiteral("shortcuts")).toArray())
    {
        const QJsonObject item = value.toObject();
        const QString cmd = item.value(QStringLiteral("cmd")).toString();
        QString kind = QStringLiteral("app");

        if (cmd == QLatin1String("builtin:keys"))
            kind = QStringLiteral("keys");
        else if (cmd == QLatin1String("builtin:text"))
            kind = QStringLiteral("text");
        else if (cmd == QLatin1String("builtin:macro"))
            kind = QStringLiteral("macro");
        else if (cmd.startsWith(QStringLiteral("builtin:")))
            kind = QStringLiteral("shortcut");

        out.append(QJsonObject{{"id", item.value(QStringLiteral("id")).toString()}, {"label", item.value(QStringLiteral("label")).toString()}, {"kind", kind}, {"state", QJsonValue(QJsonValue::Null)}, {"available", true}, {"rev", QJsonValue(QJsonValue::Null)}});
    }

    return out;
}

void DeckActions::stopSound(const QString &id)
{
    const QList<QString> keys = id.isEmpty() ? sounds_.keys() : QList<QString>{id};

    for (const QString &key : keys)
        if (QProcess *process = sounds_.take(key))
        {
            process->disconnect(this);
            process->terminate();
            process->deleteLater();
        }
}

QString DeckActions::taskOutput(const QString &id) const { return jobs_.contains(id) ? jobs_[id].output : QStringLiteral("No task output"); }

QJsonObject DeckActions::moveAudio(const QJsonObject &action)
{
    const QString app = action.value(QStringLiteral("target")).toString().trimmed().toLower();
    const QString sink = action.value(QStringLiteral("device")).toString();

    if (app.isEmpty() || app.size() > 256 || sink.isEmpty())
        return result(false, QStringLiteral("Choose an application and an active output device"));

    int moved = 0;

    for (const AppAudio::Stream &stream : AppAudio::matching(AppAudio::streams(), app))
        if (ToolRunner::run(QStringLiteral("pactl"), {QStringLiteral("move-sink-input"), QString::number(stream.index), sink}))
            ++moved;

    return moved > 0 ? result(true) : result(false, QStringLiteral("The application is not playing any audio right now"));
}

QJsonObject DeckActions::play(const QJsonObject &action, bool stream)
{
    const QString kind = player(stream);
    const QString target = action.value(QStringLiteral("target")).toString().trimmed();
    const QString id = action.value(QStringLiteral("id")).toString();

    if (kind.isEmpty())
        return result(false, QStringLiteral("Install ffplay, mpv, or vlc for audio playback"));

    if (target.isEmpty())
        return result(false, QStringLiteral("Playback target is empty"));

    // Una radio es una dirección web; un sonido, un archivo del equipo.
    if (stream ? !(target.startsWith(QStringLiteral("http://")) || target.startsWith(QStringLiteral("https://"))) : QUrl(target).scheme().size() > 1)
        return result(false, stream ? QStringLiteral("Radio stream is unavailable") : QStringLiteral("Choose a sound file on the computer"));

    stopSound(id);

    auto *process = new QProcess(this);
    const QString executable = kind == QLatin1String("vlc") ? (QStandardPaths::findExecutable(QStringLiteral("cvlc")).isEmpty() ? QStringLiteral("vlc") : QStringLiteral("cvlc")) : kind;

    process->setProgram(executable);
    process->setArguments(playerArguments(kind, target, action.value(QStringLiteral("value")).toInt(100)));
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::finished, this, [this, id, process] {
        if (sounds_.value(id) == process)
            sounds_.remove(id);

        process->deleteLater();
    });
    process->start();

    if (!process->waitForStarted(2000))
    {
        process->deleteLater();

        return result(false, stream ? QStringLiteral("Radio stream is unavailable") : QStringLiteral("The sound could not be played"));
    }

    sounds_.insert(id, process);

    return result(true);
}

QString DeckActions::player(bool stream) const
{
    Q_UNUSED(stream)

    for (const QString &tool : {QStringLiteral("ffplay"), QStringLiteral("mpv"), QStringLiteral("cvlc"), QStringLiteral("vlc")})
        if (!QStandardPaths::findExecutable(tool).isEmpty())
            return tool == QLatin1String("cvlc") ? QStringLiteral("vlc") : tool;

    return {};
}

QJsonObject DeckActions::sendOsc(const QJsonObject &action, int value)
{
    const QStringList endpoint = action.value(QStringLiteral("device")).toString().split(QLatin1Char(':'));
    bool ok = false;
    const int port = endpoint.size() == 2 ? endpoint[1].toInt(&ok) : 0;
    const QByteArray packet = oscPacket(action.value(QStringLiteral("target")).toString(), static_cast<float>(value));

    if (!ok || port <= 0 || port > 65535 || endpoint[0].isEmpty())
        return result(false, QStringLiteral("Configure an OSC host and port"));

    if (packet.isEmpty())
        return result(false, QStringLiteral("Invalid OSC address"));

    QUdpSocket socket;

    return socket.writeDatagram(packet, QHostAddress(endpoint[0]), static_cast<quint16>(port)) == packet.size() ? result(true) : result(false, QStringLiteral("The OSC message was not sent"));
}

QJsonObject DeckActions::startTask(const QJsonObject &config, const QJsonObject &action, bool stop)
{
    const QString id = action.value(QStringLiteral("id")).toString();
    const bool server = action.value(QStringLiteral("kind")).toString() == QLatin1String("server");

    if (stop)
    {
        if (!jobs_.contains(id) || jobs_[id].process == nullptr)
            return result(false, QStringLiteral("This task is not running"));

        jobs_[id].stopped = true;
        jobs_[id].process->terminate();

        return result(true);
    }

    if (jobs_.contains(id) && jobs_[id].process != nullptr)
        return result(false, QStringLiteral("This task is already running"));

    const QJsonObject item = shortcut(config, action.value(QStringLiteral("target")).toString());
    const QString cmd = item.value(QStringLiteral("cmd")).toString();

    if (item.isEmpty() || cmd.startsWith(QStringLiteral("builtin:")))
        return result(false, QStringLiteral("Choose an executable shortcut for this task"));

    auto *process = new QProcess(this);
    const QString cwd = item.value(QStringLiteral("cwd")).toString();

    process->setProgram(Shortcuts::expandHome(cmd));
    process->setArguments(QProcess::splitCommand(Shortcuts::expandHome(item.value(QStringLiteral("args")).toString())));
    process->setWorkingDirectory(cwd.isEmpty() ? QDir::homePath() : Shortcuts::expandHome(cwd));
    process->setProcessChannelMode(QProcess::MergedChannels);

    jobs_[id] = Job{{}, process, QStringLiteral("Starting"), false};

    connect(process, &QProcess::readyRead, this, [this, id, process] {
        QString &output = jobs_[id].output;

        output += QString::fromUtf8(process->readAll());

        if (output.size() > MaxOutput)
            output = output.right(MaxOutput);
    });
    connect(process, &QProcess::finished, this, [this, id, process](int code, QProcess::ExitStatus) {
        Job &job = jobs_[id];

        job.state = job.stopped ? QStringLiteral("Stopped") : (code == 0 ? QStringLiteral("Completed") : QStringLiteral("Failed (%1)").arg(code));
        job.process = nullptr;
        process->deleteLater();
    });
    connect(process, &QProcess::errorOccurred, this, [this, id](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && jobs_.contains(id))
        {
            jobs_[id].state = QStringLiteral("Failed to start");
            jobs_[id].process = nullptr;
        }
    });

    // Un servidor vive hasta 24 h y una tarea 30 min, como en el agente de Windows.
    QTimer::singleShot(server ? 24 * 3600 * 1000 : 30 * 60 * 1000, process, [this, id, process] {
        if (jobs_.contains(id) && jobs_[id].process == process)
        {
            jobs_[id].state = QStringLiteral("Timed out");
            process->kill();
        }
    });
    process->start();

    if (!process->waitForStarted(2000))
        return result(false, QStringLiteral("The configured task could not be started"));

    jobs_[id].state = QStringLiteral("Running");

    return result(true);
}
