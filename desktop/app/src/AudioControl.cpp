

// own
#include <AudioControl.hpp>
#include <ToolRunner.hpp>

// qt
#include <QDateTime>
#include <QJsonObject>
#include <QRegularExpression>
#include <QtGlobal>

namespace
{
    /// @brief Lo leído se reutiliza este rato: el panel pide el estado cada segundo y cada lectura lanza un programa.
    constexpr qint64 CacheMs = 800;

    QString out(const QString &program, const QStringList &args)
    {
        QByteArray bytes;

        return ToolRunner::run(program, args, &bytes) ? QString::fromUtf8(bytes) : QString();
    }
} // namespace

std::optional<AudioControl::Level> AudioControl::current()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (cached_ && now - cachedAt_ < CacheMs)
        return cached_;

    cached_ = read();
    cachedAt_ = now;

    return cached_;
}

QJsonValue AudioControl::json()
{
    const std::optional<Level> level = current();

    if (!level)
        return QJsonValue(QJsonValue::Null);

    return QJsonObject{{"volume", level->volume}, {"muted", level->muted}, {"canControl", true}};
}

std::optional<AudioControl::Level> AudioControl::parsePactl(const QString &volume, const QString &mute)
{
    static const QRegularExpression percent(QStringLiteral("(\\d+)%"));
    const QRegularExpressionMatch match = percent.match(volume);

    if (!match.hasMatch())
        return std::nullopt;

    return Level{mute.contains(QLatin1String("yes"), Qt::CaseInsensitive), qBound(0, match.captured(1).toInt(), 150)};
}

std::optional<AudioControl::Level> AudioControl::parseWpctl(const QString &text)
{
    static const QRegularExpression number(QStringLiteral("Volume:\\s*([0-9.]+)"));
    const QRegularExpressionMatch match = number.match(text);

    if (!match.hasMatch())
        return std::nullopt;

    return Level{text.contains(QLatin1String("[MUTED]")), qBound(0, qRound(match.captured(1).toDouble() * 100), 150)};
}

bool AudioControl::setVolume(int level)
{
    level = qBound(0, level, 100);

    bool ok = false;

#if defined(Q_OS_LINUX)
    ok = ToolRunner::run(QStringLiteral("wpctl"), {QStringLiteral("set-volume"), QStringLiteral("@DEFAULT_AUDIO_SINK@"), QString::number(level / 100.0, 'f', 2)}) || ToolRunner::run(QStringLiteral("pactl"), {QStringLiteral("set-sink-volume"), QStringLiteral("@DEFAULT_SINK@"), QStringLiteral("%1%").arg(level)});

    if (ok && level > 0)
    {
        // Subir el volumen quita el silencio, como en el agente .NET.
        if (!ToolRunner::run(QStringLiteral("wpctl"), {QStringLiteral("set-mute"), QStringLiteral("@DEFAULT_AUDIO_SINK@"), QStringLiteral("0")}))
            ToolRunner::run(QStringLiteral("pactl"), {QStringLiteral("set-sink-mute"), QStringLiteral("@DEFAULT_SINK@"), QStringLiteral("0")});
    }
#elif defined(Q_OS_MACOS)
    ok = ToolRunner::run(QStringLiteral("osascript"), {QStringLiteral("-e"), QStringLiteral("set volume output volume %1").arg(level)});

    if (ok && level > 0)
        ToolRunner::run(QStringLiteral("osascript"), {QStringLiteral("-e"), QStringLiteral("set volume without output muted")});
#endif

    cachedAt_ = 0;

    return ok;
}

bool AudioControl::step(int delta)
{
    cachedAt_ = 0;

    const std::optional<Level> level = current();

    return level && setVolume(level->volume + delta);
}

bool AudioControl::toggleMute()
{
    bool ok = false;

#if defined(Q_OS_LINUX)
    ok = ToolRunner::run(QStringLiteral("wpctl"), {QStringLiteral("set-mute"), QStringLiteral("@DEFAULT_AUDIO_SINK@"), QStringLiteral("toggle")}) || ToolRunner::run(QStringLiteral("pactl"), {QStringLiteral("set-sink-mute"), QStringLiteral("@DEFAULT_SINK@"), QStringLiteral("toggle")});
#elif defined(Q_OS_MACOS)
    const std::optional<Level> level = read();

    ok = level && ToolRunner::run(QStringLiteral("osascript"), {QStringLiteral("-e"), level->muted ? QStringLiteral("set volume without output muted") : QStringLiteral("set volume with output muted")});
#endif

    cachedAt_ = 0;

    return ok;
}

std::optional<AudioControl::Level> AudioControl::read() const
{
#if defined(Q_OS_LINUX)
    if (const auto level = parseWpctl(out(QStringLiteral("wpctl"), {QStringLiteral("get-volume"), QStringLiteral("@DEFAULT_AUDIO_SINK@")})))
        return level;

    return parsePactl(out(QStringLiteral("pactl"), {QStringLiteral("get-sink-volume"), QStringLiteral("@DEFAULT_SINK@")}), out(QStringLiteral("pactl"), {QStringLiteral("get-sink-mute"), QStringLiteral("@DEFAULT_SINK@")}));
#elif defined(Q_OS_MACOS)
    const QString volume = out(QStringLiteral("osascript"), {QStringLiteral("-e"), QStringLiteral("output volume of (get volume settings)")}).trimmed();
    const QString muted = out(QStringLiteral("osascript"), {QStringLiteral("-e"), QStringLiteral("output muted of (get volume settings)")}).trimmed();
    bool ok = false;
    const int level = volume.toInt(&ok);

    return ok ? std::optional<Level>(Level{muted == QLatin1String("true"), level}) : std::nullopt;
#else
    return std::nullopt;
#endif
}
