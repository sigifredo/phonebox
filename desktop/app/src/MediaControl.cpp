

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

QByteArray MediaControl::artBytes() const { return art_.bytes(); }

QString MediaControl::artMime() const { return art_.mime(); }

bool MediaControl::control(const QString &action, qint64 ms)
{
    QStringList args = playerArgs();

    if (action == QLatin1String("playpause"))
        args << QStringLiteral("play-pause");
    else if (action == QLatin1String("next"))
        args << QStringLiteral("next");
    else if (action == QLatin1String("prev"))
        args << QStringLiteral("previous");
    else if (action == QLatin1String("play") || action == QLatin1String("pause") || action == QLatin1String("stop"))
        args << action;
    else if (action == QLatin1String("seek") && ms >= 0)
        args << QStringLiteral("position") << QString::number(ms / 1000.0, 'f', 3);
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
    const QString format = QStringList({QStringLiteral("{{playerName}}"), QStringLiteral("{{status}}"), QStringLiteral("{{title}}"), QStringLiteral("{{artist}}"), QStringLiteral("{{album}}"), QStringLiteral("{{position}}"), QStringLiteral("{{mpris:length}}"), QStringLiteral("{{mpris:artUrl}}"), QStringLiteral("{{playerInstance}}")}).join(Sep);

    if (ToolRunner::run(QStringLiteral("playerctl"), playerArgs() + QStringList{QStringLiteral("metadata"), QStringLiteral("--format"), format}, &bytes))
        cached_ = parse(QString::fromUtf8(bytes).trimmed());
#endif

    art_.request(cached_ ? cached_->artUrl : QString());

    return cached_;
}

QJsonValue MediaControl::json()
{
    const std::optional<Snapshot> media = current();

    if (!media)
        return QJsonValue(QJsonValue::Null);

    return QJsonObject{{"app", media->app}, {"title", media->title}, {"artist", media->artist}, {"album", media->album}, {"playing", media->playing}, {"posMs", static_cast<double>(media->posMs)}, {"durMs", static_cast<double>(media->durMs)}, {"artId", art_.id()}, {"canSeek", media->canSeek}, {"playbackRate", 1.0}};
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
    media.artUrl = parts.value(7);
    media.player = parts.value(8);

    return media;
}

bool MediaControl::select(int step)
{
#if defined(Q_OS_LINUX)
    QByteArray out;

    if (!ToolRunner::run(QStringLiteral("playerctl"), {QStringLiteral("--list-all")}, &out))
        return false;

    const QStringList players = QString::fromUtf8(out).split(QLatin1Char('\n'), Qt::SkipEmptyParts);

    if (players.size() < 2)
        return false;

    // El que se ve ahora es el elegido, y si no el primero (el que `playerctl` usa).
    int index = selected_.isEmpty() ? 0 : players.indexOf(selected_);

    if (index < 0)
        index = 0;

    selected_ = players[((index + (step < 0 ? -1 : 1)) % players.size() + players.size()) % players.size()];
    cachedAt_ = 0;

    return current().has_value();
#else
    Q_UNUSED(step)

    return false;
#endif
}

QStringList MediaControl::playerArgs() const { return selected_.isEmpty() ? QStringList() : QStringList{QStringLiteral("--player=%1").arg(selected_)}; }
