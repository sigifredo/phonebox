

// own
#include <PushStore.hpp>

// qt
#include <QDateTime>
#include <QJsonArray>
#include <QMutexLocker>

PushStore::PushStore(QObject *parent)
    : QObject(parent)
    , version_(QDateTime::currentMSecsSinceEpoch())
{
}

QStringList PushStore::deviceIds(const QStringList &values)
{
    QStringList ids;

    for (const QString &value : values)
    {
        if (value.isEmpty() || value.size() > 32 || ids.contains(value))
            continue;

        bool valid = true;

        for (const QChar c : value)
            valid = valid && c.unicode() < 128 && c.isLetterOrNumber();

        if (valid)
            ids.append(value);

        if (ids.size() == 32)
            break;
    }

    return ids;
}

PushStore::Event PushStore::publish(const QString &kind, const QJsonValue &data)
{
    Event event;

    {
        QMutexLocker locker(&lock_);

        event = Event{++seq_, kind, data, QDateTime::currentMSecsSinceEpoch()};
        events_.append(event);

        while (events_.size() > MaxEvents)
            events_.removeFirst();
    }

    emit emitted();

    return event;
}

bool PushStore::reaches(const Event &event, const QString &device)
{
    if (event.kind != QLatin1String("goto") || !event.data.isObject() || !event.data.toObject().value(QStringLiteral("devices")).isArray())
        return true;

    if (device.isEmpty())
        return false;

    for (const QJsonValue &id : event.data.toObject().value(QStringLiteral("devices")).toArray())
        if (id.toString() == device)
            return true;

    return false;
}

qint64 PushStore::seq() const
{
    QMutexLocker locker(&lock_);

    return seq_;
}

QList<PushStore::Event> PushStore::since(qint64 seq) const
{
    const qint64 cutoff = QDateTime::currentMSecsSinceEpoch() - 60000;
    QList<Event> out;

    QMutexLocker locker(&lock_);

    for (const Event &event : events_)
        if (event.seq > seq && event.at > cutoff)
            out.append(event);

    return out;
}

QJsonObject PushStore::toJson(const Event &event)
{
    return QJsonObject{{"seq", event.seq}, {"kind", event.kind}, {"data", event.data.isUndefined() ? QJsonValue(QJsonValue::Null) : event.data}, {"at", event.at}};
}

qint64 PushStore::version() const
{
    QMutexLocker locker(&lock_);

    return version_;
}
