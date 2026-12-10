

// own
#include <MediaControl.hpp>
#include <ToolRunner.hpp>

// qt
#include <QDateTime>
#include <QJsonObject>
#include <QStringList>

namespace
{
    constexpr qint64 CacheMs = 800;
    constexpr QChar Sep = QChar(0x1F);
} // namespace

bool MediaControl::control(const QString &action, qint64 ms)
{
    QStringList args;

    if (action == QLatin1String("playpause"))
        args = {QStringLiteral("play-pause")};
    else if (action == QLatin1String("next"))
        args = {QStringLiteral("next")};
    else if (action == QLatin1String("prev"))
        args = {QStringLiteral("previous")};
    else if (action == QLatin1String("play") || action == QLatin1String("pause") || action == QLatin1String("stop"))
        args = {action};
    else if (action == QLatin1String("seek") && ms >= 0)
        args = {QStringLiteral("position"), QString::number(ms / 1000.0, 'f', 3)};
    else
        return false;

#if defined(Q_OS_LINUX)
    const bool ok = ToolRunner::run(QStringLiteral("playerctl"), args);

    cachedAt_ = 0;

    return ok;
#else
    return false;
#endif
}

std::optional<MediaControl::Snapshot> MediaControl::current()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (now - cachedAt_ < CacheMs)
        return cached_;

    cachedAt_ = now;
    cached_.reset();

#if defined(Q_OS_LINUX)
    QByteArray bytes;
    const QString format = QStringList({QStringLiteral("{{playerName}}"), QStringLiteral("{{status}}"), QStringLiteral("{{title}}"), QStringLiteral("{{artist}}"), QStringLiteral("{{album}}"), QStringLiteral("{{position}}"), QStringLiteral("{{mpris:length}}")}).join(Sep);

    if (ToolRunner::run(QStringLiteral("playerctl"), {QStringLiteral("metadata"), QStringLiteral("--format"), format}, &bytes))
        cached_ = parse(QString::fromUtf8(bytes).trimmed());
#endif

    return cached_;
}

QJsonValue MediaControl::json()
{
    const std::optional<Snapshot> media = current();

    if (!media)
        return QJsonValue(QJsonValue::Null);

    return QJsonObject{{"app", media->app}, {"title", media->title}, {"artist", media->artist}, {"album", media->album}, {"playing", media->playing}, {"posMs", static_cast<double>(media->posMs)}, {"durMs", static_cast<double>(media->durMs)}, {"artId", 0}, {"canSeek", media->canSeek}, {"playbackRate", 1.0}};
}

std::optional<MediaControl::Snapshot> MediaControl::parse(const QString &line)
{
    const QStringList parts = line.split(Sep);

    if (parts.size() < 7)
        return std::nullopt;

    // Un reproductor parado y sin pista no es «algo suena».
    if (parts[1] == QLatin1String("Stopped") && parts[2].isEmpty())
        return std::nullopt;

    Snapshot media;

    media.app = parts[0];
    media.playing = parts[1] == QLatin1String("Playing");
    media.title = parts[2];
    media.artist = parts[3];
    media.album = parts[4];
    media.posMs = parts[5].toLongLong() / 1000;
    media.durMs = parts[6].toLongLong() / 1000;
    media.canSeek = media.durMs > 0;

    return media;
}
