

// own
#include <AppPaths.hpp>
#include <PushStore.hpp>

// qt
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutexLocker>
#include <QRegularExpression>

#define CLASS_NAME "PushStore"
#define PHONEBOX_WARNING() qWarning().noquote() << "[" CLASS_NAME "]"

namespace
{
    constexpr int SaveDelayMs = 2000;

    /// @brief Cuántos arreglos y objetos se anidan en @p value; un valor suelto es 0.
    int depth(const QJsonValue &value)
    {
        int deepest = 0;

        if (value.isObject())
        {
            const QJsonObject object = value.toObject();

            for (auto it = object.begin(); it != object.end(); ++it)
                deepest = qMax(deepest, depth(it.value()));

            return deepest + 1;
        }

        if (value.isArray())
        {
            for (const QJsonValue &item : value.toArray())
                deepest = qMax(deepest, depth(item));

            return deepest + 1;
        }

        return 0;
    }
} // namespace

PushStore::PushStore(const QString &dataPath, QObject *parent)
    : QObject(parent)
    , dataPath_(dataPath)
    , version_(QDateTime::currentMSecsSinceEpoch())
{
    saveTimer_.setSingleShot(true);
    saveTimer_.setInterval(SaveDelayMs);

    // Los valores que vencen cambian la versión: se revisan cada segundo, que es lo que tarda el teléfono en leerla.
    purgeTimer_.setInterval(1000);

    connect(&purgeTimer_, &QTimer::timeout, this, &PushStore::purgeExpired);
    connect(&saveTimer_, &QTimer::timeout, this, &PushStore::save);
    purgeTimer_.start();
    load();
}

PushStore::~PushStore()
{
    if (saveTimer_.isActive())
    {
        saveTimer_.stop();
        save();
    }
}

void PushStore::clear()
{
    {
        QMutexLocker locker(&lock_);

        items_.clear();

        const qint64 previous = version_;

        version_ = nextVersion();
        enqueue(QStringLiteral("push"), QJsonObject{{"baseVersion", static_cast<double>(previous)}, {"version", static_cast<double>(version_)}, {"clear", true}});
    }

    saveTimer_.start();
    emit emitted();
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

PushStore::Item PushStore::get(const QString &key) const
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QMutexLocker locker(&lock_);
    const auto it = items_.constFind(key);

    if (it == items_.constEnd() || (it->expiresAt > 0 && it->expiresAt <= now))
        return {};

    return *it;
}

PushStore::Event PushStore::publish(const QString &kind, const QJsonValue &data)
{
    Event event;

    {
        QMutexLocker locker(&lock_);

        event = enqueue(kind, data);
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

bool PushStore::remove(const QString &key)
{
    {
        QMutexLocker locker(&lock_);

        if (items_.remove(key) == 0)
            return false;

        const qint64 previous = version_;

        version_ = nextVersion();
        enqueue(QStringLiteral("push"), QJsonObject{{"baseVersion", static_cast<double>(previous)}, {"version", static_cast<double>(version_)}, {"key", key}, {"item", QJsonValue(QJsonValue::Null)}});
    }

    saveTimer_.start();
    emit emitted();

    return true;
}

qint64 PushStore::seq() const
{
    QMutexLocker locker(&lock_);

    return seq_;
}

QString PushStore::set(const QString &key, const QJsonValue &data, int ttlSec)
{
    if (!validKey(key))
        return QStringLiteral("key must be 1-64 characters: letters, digits, '.', '_' or '-'");

    if (depth(data) > MaxDepth)
        return QStringLiteral("value nested too deeply (max %1 levels of arrays and objects)").arg(MaxDepth);

    // Los vencidos no cuentan contra el límite.
    purgeExpired();

    // También vale {"ttl": 300, ...} dentro del valor.
    if (ttlSec <= 0 && data.isObject() && data.toObject().value(QStringLiteral("ttl")).isDouble())
        ttlSec = data.toObject().value(QStringLiteral("ttl")).toInt();

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    Item item;

    item.data = data;
    item.at = now;
    item.expiresAt = ttlSec > 0 ? now + static_cast<qint64>(ttlSec) * 1000 : 0;

    {
        QMutexLocker locker(&lock_);

        if (!items_.contains(key) && items_.size() >= MaxItems)
            return QStringLiteral("too many keys (max %1); delete some first").arg(MaxItems);

        items_.insert(key, item);

        const qint64 previous = version_;

        version_ = nextVersion();
        enqueue(QStringLiteral("push"), QJsonObject{{"baseVersion", static_cast<double>(previous)}, {"version", static_cast<double>(version_)}, {"key", key}, {"item", toJson(item)}});
    }

    saveTimer_.start();
    emit emitted();

    return {};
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

QJsonObject PushStore::snapshot() const
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QJsonObject out;

    QMutexLocker locker(&lock_);

    for (auto it = items_.begin(); it != items_.end(); ++it)
        if (it->expiresAt <= 0 || it->expiresAt > now)
            out.insert(it.key(), toJson(*it));

    return out;
}

QJsonObject PushStore::toJson(const Event &event)
{
    return QJsonObject{{"seq", event.seq}, {"kind", event.kind}, {"data", event.data.isUndefined() ? QJsonValue(QJsonValue::Null) : event.data}, {"at", event.at}};
}

QJsonObject PushStore::toJson(const Item &item)
{
    return QJsonObject{{"data", item.data}, {"at", static_cast<double>(item.at)}, {"expiresAt", item.expiresAt > 0 ? QJsonValue(static_cast<double>(item.expiresAt)) : QJsonValue(QJsonValue::Null)}};
}

bool PushStore::validKey(const QString &key)
{
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9_.\\-]{1,64}$"));

    return valid.match(key).hasMatch();
}

qint64 PushStore::version() const
{
    QMutexLocker locker(&lock_);

    return version_;
}

PushStore::Event PushStore::enqueue(const QString &kind, const QJsonValue &data)
{
    const Event event{++seq_, kind, data, QDateTime::currentMSecsSinceEpoch()};

    events_.append(event);

    while (events_.size() > MaxEvents)
    {
        // Los valores empujados pueden cambiar cada segundo: se descartan antes que los avisos y los cambios de página,
        // porque el teléfono puede volver a pedirlos a /api/push cuando nota la cadena rota.
        qsizetype victim = 0;

        for (qsizetype i = 0; i < events_.size(); ++i)
        {
            if (events_[i].kind == QLatin1String("push"))
            {
                victim = i;
                break;
            }
        }

        events_.removeAt(victim);
    }

    return event;
}

void PushStore::load()
{
    if (dataPath_.isEmpty())
        return;

    QFile file(dataPath_);

    if (!file.open(QIODevice::ReadOnly))
        return;

    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();

    // Un valor a la vez: uno dañado no se lleva a los demás. Las claves se escriben como .NET (Data, At, ExpiresAt).
    for (auto it = root.begin(); it != root.end(); ++it)
    {
        if (!validKey(it.key()) || !it.value().isObject())
            continue;

        const QJsonObject object = it.value().toObject();
        const QJsonValue data = object.contains(QStringLiteral("Data")) ? object.value(QStringLiteral("Data")) : object.value(QStringLiteral("data"));

        if (data.isUndefined())
            continue;

        Item item;

        item.data = data;
        item.at = static_cast<qint64>(object.contains(QStringLiteral("At")) ? object.value(QStringLiteral("At")).toDouble() : object.value(QStringLiteral("at")).toDouble());
        item.expiresAt = static_cast<qint64>(object.contains(QStringLiteral("ExpiresAt")) ? object.value(QStringLiteral("ExpiresAt")).toDouble() : object.value(QStringLiteral("expiresAt")).toDouble());
        items_.insert(it.key(), item);
    }
}

qint64 PushStore::nextVersion() const { return qMax(QDateTime::currentMSecsSinceEpoch(), version_ + 1); }

void PushStore::save()
{
    if (dataPath_.isEmpty())
        return;

    QJsonObject root;

    {
        QMutexLocker locker(&lock_);

        for (auto it = items_.begin(); it != items_.end(); ++it)
            root.insert(it.key(), QJsonObject{{"Data", it->data}, {"At", static_cast<double>(it->at)}, {"ExpiresAt", it->expiresAt > 0 ? QJsonValue(static_cast<double>(it->expiresAt)) : QJsonValue(QJsonValue::Null)}});
    }

    if (!AppPaths::writePrivate(dataPath_, QJsonDocument(root).toJson(QJsonDocument::Compact)))
    {
        PHONEBOX_WARNING() << "no se pudieron guardar los datos empujados en" << dataPath_;
        saveTimer_.start();
    }
}

void PushStore::purgeExpired()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QJsonArray removed;

    {
        QMutexLocker locker(&lock_);

        for (auto it = items_.begin(); it != items_.end();)
        {
            if (it->expiresAt > 0 && it->expiresAt <= now)
            {
                removed.append(it.key());
                it = items_.erase(it);
            }
            else
            {
                ++it;
            }
        }

        if (removed.isEmpty())
            return;

        const qint64 previous = version_;

        version_ = nextVersion();
        enqueue(QStringLiteral("push"), QJsonObject{{"baseVersion", static_cast<double>(previous)}, {"version", static_cast<double>(version_)}, {"remove", removed}});
    }

    // Vencer un valor también es un cambio: los teléfonos lo sueltan.
    saveTimer_.start();
    emit emitted();
}
