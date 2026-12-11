

// own
#include <Mpris.hpp>
#include <SleepTimer.hpp>

// qt
#include <QDateTime>
#include <QJsonObject>
#include <QtGlobal>

double SleepTimer::fadeFactor(qint64 remainingMs)
{
    if (remainingMs >= FadeMs)
        return 1.0;

    return qBound(0.0, static_cast<double>(remainingMs) / FadeMs, 1.0);
}

SleepTimer &SleepTimer::instance()
{
    static SleepTimer timer;

    return timer;
}

QJsonArray SleepTimer::json() const
{
    QJsonArray out;

    for (auto it = deadlines_.constBegin(); it != deadlines_.constEnd(); ++it)
        out.append(QJsonObject{{"id", it.key()}, {"at", static_cast<double>(it.value())}});

    return out;
}

void SleepTimer::set(const QString &player, int minutes)
{
    restore(player);

    if (minutes <= 0)
        deadlines_.remove(player);
    else
        deadlines_.insert(player, QDateTime::currentMSecsSinceEpoch() + qBound(1, minutes, 360) * 60000LL);

    if (deadlines_.isEmpty())
        timer_.stop();
    else if (!timer_.isActive())
        timer_.start();
}

SleepTimer::SleepTimer(QObject *parent)
    : QObject(parent)
{
    timer_.setInterval(1000);

    connect(&timer_, &QTimer::timeout, this, &SleepTimer::tick);
}

void SleepTimer::restore(const QString &player)
{
    const QHash<int, Fade> saved = fades_.take(player);

    if (saved.isEmpty())
        return;

    // Solo se devuelve lo que sigue como lo dejó el temporizador: un cambio a mano del usuario se respeta.
    for (const AppAudio::Stream &stream : AppAudio::matching(AppAudio::streams(), player))
        if (saved.contains(stream.index) && stream.volume == saved[stream.index].applied)
            AppAudio::apply({stream}, saved[stream.index].original, -1);
}

void SleepTimer::tick()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const QList<QString> players = deadlines_.keys();

    for (const QString &player : players)
    {
        const qint64 remaining = deadlines_.value(player) - now;

        if (remaining <= FadeMs && remaining > 0)
        {
            QHash<int, Fade> &saved = fades_[player];

            for (const AppAudio::Stream &stream : AppAudio::matching(AppAudio::streams(), player))
            {
                if (!saved.contains(stream.index))
                    saved.insert(stream.index, Fade{stream.volume, stream.volume});

                Fade &fade = saved[stream.index];

                // Un cambio a mano del volumen se queda con él: el temporizador ya no lo toca.
                if (stream.volume != fade.applied)
                {
                    fade.original = -1;
                    fade.applied = stream.volume;

                    continue;
                }

                if (fade.original < 0)
                    continue;

                const int volume = qRound(fade.original * fadeFactor(remaining));

                if (AppAudio::apply({stream}, volume, -1))
                    fade.applied = volume;
            }
        }

        if (remaining <= 0)
        {
            for (const Mpris::Candidate &candidate : Mpris::readAll())
                if (candidate.media.player == player)
                    Mpris::call(candidate.service, QStringLiteral("Pause"));

            deadlines_.remove(player);
            restore(player);
        }
    }

    if (deadlines_.isEmpty())
        timer_.stop();
}
