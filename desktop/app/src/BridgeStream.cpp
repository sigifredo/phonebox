

// own
#include <BridgeStream.hpp>

// qt
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutexLocker>
#include <QStringList>

BridgeStream::BridgeStream(std::function<qint64()> clock, QObject *parent)
    : QObject(parent)
    , clock_(clock ? std::move(clock) : [] { return QDateTime::currentMSecsSinceEpoch(); })
{
}

void BridgeStream::clear()
{
    QMutexLocker locker(&lock_);

    events_.clear();
}

QByteArray BridgeStream::frame(const Event &event)
{
    const QByteArray data = QJsonDocument(QJsonObject{{"seq", static_cast<double>(event.seq)}, {"text", event.text}}).toJson(QJsonDocument::Compact);

    return "id: " + QByteArray::number(event.seq) + "\nevent: " + event.name.toUtf8() + "\ndata: " + data + "\n\n";
}

std::optional<qint64> BridgeStream::lastEventId(const QStringList &headers)
{
    // Un solo encabezado, solo dígitos y de hasta 19: cualquier otra cosa cuenta como ninguno.
    if (headers.size() != 1 || headers[0].isEmpty() || headers[0].size() > 19)
        return std::nullopt;

    for (const QChar &ch : headers[0])
        if (ch < QLatin1Char('0') || ch > QLatin1Char('9'))
            return std::nullopt;

    bool ok = false;
    const qint64 id = headers[0].toLongLong(&ok);

    return ok ? std::optional<qint64>(id) : std::nullopt;
}

void BridgeStream::prune()
{
    QMutexLocker locker(&lock_);

    removeExpired();
}

BridgeStream::Event BridgeStream::publish(const QString &name, const QString &text, const QString &origin)
{
    Event event;

    {
        QMutexLocker locker(&lock_);

        removeExpired();
        event = Event{clock_(), name, origin, ++seq_, text};
        events_.append(event);

        while (events_.size() > MaxEvents)
            events_.removeFirst();
    }

    emit emitted();

    return event;
}

BridgeStream::Resumed BridgeStream::resume(std::optional<qint64> lastEventId, const QString &device)
{
    QMutexLocker locker(&lock_);

    removeExpired();

    // Un id por encima del actual viene de antes de un reinicio (la numeración vuelve a 1): contarlo saltaría todo lo de esta vez.
    if (!lastEventId || *lastEventId > seq_)
        return {{}, seq_};

    return {after(*lastEventId, device), seq_};
}

qint64 BridgeStream::seq() const
{
    QMutexLocker locker(&lock_);

    return seq_;
}

QList<BridgeStream::Event> BridgeStream::since(qint64 seq, const QString &device)
{
    QMutexLocker locker(&lock_);

    removeExpired();

    return after(seq, device);
}

bool BridgeStream::stillQueued(qint64 seq)
{
    QMutexLocker locker(&lock_);

    removeExpired();

    for (const Event &event : events_)
        if (event.seq == seq)
            return true;

    return false;
}

QList<BridgeStream::Event> BridgeStream::after(qint64 seq, const QString &device) const
{
    QList<Event> out;

    for (const Event &event : events_)
        if (event.seq > seq && (device.isEmpty() || event.origin != device))
            out.append(event);

    return out;
}

void BridgeStream::removeExpired()
{
    const qint64 now = clock_();

    while (!events_.isEmpty() && now - events_.first().atMs >= ReplayWindowMs)
        events_.removeFirst();
}
