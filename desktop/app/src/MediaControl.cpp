

// own
#include <MediaControl.hpp>
#include <Mpris.hpp>

// qt
#include <QDateTime>
#include <QJsonObject>
#include <QStringList>

namespace
{
    constexpr qint64 CacheMs = 800;
} // namespace

QByteArray MediaControl::artBytes() const { return art_.bytes(); }

QString MediaControl::artMime() const { return art_.mime(); }

bool MediaControl::control(const QString &action, qint64 ms)
{
    const QString service = target();

    if (service.isEmpty())
        return false;

    bool ok = false;

    if (action == QLatin1String("playpause"))
        ok = Mpris::call(service, QStringLiteral("PlayPause"));
    else if (action == QLatin1String("next"))
        ok = Mpris::call(service, QStringLiteral("Next"));
    else if (action == QLatin1String("prev"))
        ok = Mpris::call(service, QStringLiteral("Previous"));
    else if (action == QLatin1String("play"))
        ok = Mpris::call(service, QStringLiteral("Play"));
    else if (action == QLatin1String("pause"))
        ok = Mpris::call(service, QStringLiteral("Pause"));
    else if (action == QLatin1String("stop"))
        ok = Mpris::call(service, QStringLiteral("Stop"));
    else if (action == QLatin1String("seek") && ms >= 0)
        ok = Mpris::seek(service, ms);

    cachedAt_ = 0;

    return ok;
}

std::optional<MediaControl::Snapshot> MediaControl::current()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (now - cachedAt_ < CacheMs)
        return cached_;

    cachedAt_ = now;
    cached_.reset();

    const QList<Mpris::Candidate> all = Mpris::readAll();

    players_.clear();

    for (const Mpris::Candidate &candidate : all)
        players_.append(candidate.service);

    if (const std::optional<Mpris::Candidate> best = Mpris::best(all, selected_))
    {
        cached_ = best->media;
        shown_ = best->service;
    }
    else
    {
        shown_.clear();
    }

    art_.request(cached_ ? cached_->artUrl : QString());

    return cached_;
}

QJsonValue MediaControl::json()
{
    const std::optional<Snapshot> media = current();

    if (!media)
        return QJsonValue(QJsonValue::Null);

    return QJsonObject{{"app", media->app}, {"title", media->title}, {"artist", media->artist}, {"album", media->album}, {"playing", media->playing}, {"posMs", static_cast<double>(media->posMs)}, {"durMs", static_cast<double>(media->durMs)}, {"artId", art_.id()}, {"canSeek", media->canSeek}, {"playbackRate", 1.0}, {"players", static_cast<int>(players_.size())}, {"playerIndex", qMax<qsizetype>(0, players_.indexOf(shown_))}};
}

bool MediaControl::select(int step)
{
    current();

    const QStringList players = players_;

    if (players.size() < 2)
        return false;

    // El que se ve ahora es el elegido, y si no el que se está mostrando.
    int index = players.indexOf(selected_.isEmpty() ? shown_ : selected_);

    if (index < 0)
        index = 0;

    selected_ = players[((index + (step < 0 ? -1 : 1)) % players.size() + players.size()) % players.size()];
    cachedAt_ = 0;

    return current().has_value();
}

QString MediaControl::target()
{
    // Un reproductor elegido que se cerró vuelve a ser el que suena.
    if (!selected_.isEmpty() && players_.contains(selected_))
        return selected_;

    current();

    return shown_;
}
