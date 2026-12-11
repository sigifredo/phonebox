

// own
#include <Mpris.hpp>

// qt
#include <algorithm>
#include <QRegularExpression>

#if defined(PHONEBOX_HAS_DBUS)
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#endif

namespace
{
    constexpr int TimeoutMs = 500;
    const QString PlayerInterface = QStringLiteral("org.mpris.MediaPlayer2.Player");
    const QString Prefix = QStringLiteral("org.mpris.MediaPlayer2.");

    /// @brief La integración de Plasma con el navegador repite a Brave, Chrome o Firefox: un reproductor propio gana a ella.
    bool isMirror(const QString &service) { return service.startsWith(Prefix + QStringLiteral("plasma-browser-integration")); }

#if defined(PHONEBOX_HAS_DBUS)
    QVariantMap mapOf(const QVariant &value)
    {
        if (value.canConvert<QDBusArgument>())
            return qdbus_cast<QVariantMap>(value.value<QDBusArgument>());

        return value.toMap();
    }

    QString artistOf(const QVariant &value)
    {
        QStringList list;

        if (value.canConvert<QDBusArgument>())
            list = qdbus_cast<QStringList>(value.value<QDBusArgument>());
        else if (value.typeId() == QMetaType::QStringList)
            list = value.toStringList();
        else
            list = QStringList{value.toString()};

        list.removeAll(QString());

        return list.join(QStringLiteral(", "));
    }

    QDBusMessage message(const QString &service, const QString &interface, const QString &method)
    {
        return QDBusMessage::createMethodCall(service, QStringLiteral("/org/mpris/MediaPlayer2"), interface, method);
    }

    QVariantMap allProperties(const QString &service)
    {
        QDBusConnection bus = QDBusConnection::sessionBus();

        if (!bus.isConnected())
            return {};

        QDBusMessage get = message(service, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));

        get << PlayerInterface;

        const QDBusMessage reply = bus.call(get, QDBus::Block, TimeoutMs);

        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
            return {};

        QVariantMap properties = qdbus_cast<QVariantMap>(reply.arguments().first());

        // Algunos reproductores no incluyen la posición en el conjunto: se pide aparte.
        if (!properties.contains(QStringLiteral("Position")))
        {
            QDBusMessage position = message(service, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));

            position << PlayerInterface << QStringLiteral("Position");

            const QDBusMessage answer = bus.call(position, QDBus::Block, TimeoutMs);

            if (answer.type() == QDBusMessage::ReplyMessage && !answer.arguments().isEmpty())
                properties.insert(QStringLiteral("Position"), answer.arguments().first().value<QDBusVariant>().variant());
        }

        return properties;
    }
#endif
} // namespace

std::optional<Mpris::Candidate> Mpris::best(const QList<Candidate> &candidates, const QString &selected)
{
    if (candidates.isEmpty())
        return std::nullopt;

    if (!selected.isEmpty())
        for (const Candidate &candidate : candidates)
            if (candidate.service == selected)
                return candidate;

    const Candidate *found = nullptr;

    for (const Candidate &candidate : candidates)
        if (candidate.media.playing && (!found || (isMirror(found->service) && !isMirror(candidate.service))))
            found = &candidate;

    if (found)
        return *found;

    for (const Candidate &candidate : candidates)
        if (!found || (isMirror(found->service) && !isMirror(candidate.service)))
            found = &candidate;

    return *found;
}

bool Mpris::call(const QString &service, const QString &method)
{
#if defined(PHONEBOX_HAS_DBUS)
    QDBusConnection bus = QDBusConnection::sessionBus();

    if (!bus.isConnected() || !service.startsWith(Prefix))
        return false;

    return bus.call(message(service, PlayerInterface, method), QDBus::Block, TimeoutMs).type() == QDBusMessage::ReplyMessage;
#else
    Q_UNUSED(service)
    Q_UNUSED(method)

    return false;
#endif
}

std::optional<MediaControl::Snapshot> Mpris::fromProperties(const QString &service, const QVariantMap &properties)
{
#if defined(PHONEBOX_HAS_DBUS)
    const QVariantMap metadata = mapOf(properties.value(QStringLiteral("Metadata")));
    const QString status = properties.value(QStringLiteral("PlaybackStatus")).toString();
    const QString title = metadata.value(QStringLiteral("xesam:title")).toString();

    // Sin estado conocido, o parado y sin pista: nada suena.
    if (status.isEmpty() || (status == QLatin1String("Stopped") && title.isEmpty()) || (title.isEmpty() && metadata.isEmpty()))
        return std::nullopt;

    MediaControl::Snapshot media;

    media.album = metadata.value(QStringLiteral("xesam:album")).toString();
    media.app = shortName(service);
    media.artUrl = metadata.value(QStringLiteral("mpris:artUrl")).toString();
    media.artist = artistOf(metadata.value(QStringLiteral("xesam:artist")));
    media.durMs = metadata.value(QStringLiteral("mpris:length")).toLongLong() / 1000;
    media.player = instance(service);
    media.playing = status == QLatin1String("Playing");
    media.posMs = qMax<qint64>(0, properties.value(QStringLiteral("Position")).toLongLong() / 1000);
    media.title = title;
    media.canSeek = media.durMs > 0 && properties.value(QStringLiteral("CanSeek"), true).toBool();
    media.canShuffle = properties.contains(QStringLiteral("Shuffle")) && properties.value(QStringLiteral("CanControl"), true).toBool();
    media.shuffle = properties.value(QStringLiteral("Shuffle")).toBool();
    media.canRepeat = properties.contains(QStringLiteral("LoopStatus")) && properties.value(QStringLiteral("CanControl"), true).toBool();
    media.repeat = properties.value(QStringLiteral("LoopStatus"), QStringLiteral("None")).toString();

    return media;
#else
    Q_UNUSED(service)
    Q_UNUSED(properties)

    return std::nullopt;
#endif
}

QString Mpris::instance(const QString &service) { return service.startsWith(Prefix) ? service.mid(Prefix.size()) : service; }

std::optional<MediaControl::Snapshot> Mpris::read(const QString &service)
{
#if defined(PHONEBOX_HAS_DBUS)
    return fromProperties(service, allProperties(service));
#else
    Q_UNUSED(service)

    return std::nullopt;
#endif
}

QList<Mpris::Candidate> Mpris::readAll()
{
    QList<Candidate> out;

    for (const QString &service : services())
    {
        // `playerctld` solo repite al último reproductor que sonó: no es otra fuente.
        if (service.startsWith(Prefix + QStringLiteral("playerctld")))
            continue;

        if (const std::optional<MediaControl::Snapshot> media = read(service))
            out.append(Candidate{*media, service});
    }

    // La integración de Plasma es una fuente más (otra pestaña del navegador), salvo que enseñe lo mismo que otro reproductor.
    for (qsizetype i = out.size() - 1; i >= 0; --i)
    {
        if (!isMirror(out[i].service))
            continue;

        for (const Candidate &other : out)
            if (!isMirror(other.service) && other.media.title == out[i].media.title && other.media.artist == out[i].media.artist)
            {
                out.removeAt(i);

                break;
            }
    }

    return out;
}

#if defined(PHONEBOX_HAS_DBUS)
namespace
{
    bool setPlayerProperty(const QString &service, const QString &name, const QVariant &value)
    {
        QDBusConnection bus = QDBusConnection::sessionBus();

        if (!bus.isConnected() || !service.startsWith(QStringLiteral("org.mpris.MediaPlayer2.")))
            return false;

        QDBusMessage set = QDBusMessage::createMethodCall(service, QStringLiteral("/org/mpris/MediaPlayer2"), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Set"));

        set << QStringLiteral("org.mpris.MediaPlayer2.Player") << name << QVariant::fromValue(QDBusVariant(value));

        return bus.call(set, QDBus::Block, 1500).type() == QDBusMessage::ReplyMessage;
    }
} // namespace
#endif

bool Mpris::setLoop(const QString &service, const QString &status)
{
#if defined(PHONEBOX_HAS_DBUS)
    return setPlayerProperty(service, QStringLiteral("LoopStatus"), status);
#else
    Q_UNUSED(service)
    Q_UNUSED(status)

    return false;
#endif
}

bool Mpris::setShuffle(const QString &service, bool on)
{
#if defined(PHONEBOX_HAS_DBUS)
    return setPlayerProperty(service, QStringLiteral("Shuffle"), on);
#else
    Q_UNUSED(service)
    Q_UNUSED(on)

    return false;
#endif
}

bool Mpris::seek(const QString &service, qint64 positionMs)
{
#if defined(PHONEBOX_HAS_DBUS)
    QDBusConnection bus = QDBusConnection::sessionBus();

    if (!bus.isConnected() || !service.startsWith(Prefix) || positionMs < 0)
        return false;

    const QVariantMap properties = allProperties(service);

    if (!properties.value(QStringLiteral("CanSeek"), true).toBool())
        return false;

    // `SetPosition` pide la pista a la que se refiere, para no mover la siguiente si cambió justo ahora.
    const QVariantMap metadata = mapOf(properties.value(QStringLiteral("Metadata")));
    const QVariant track = metadata.value(QStringLiteral("mpris:trackid"));
    const QString trackPath = track.canConvert<QDBusObjectPath>() ? track.value<QDBusObjectPath>().path() : track.toString();

    if (!trackPath.isEmpty() && QDBusObjectPath(trackPath).path() == trackPath)
    {
        QDBusMessage set = message(service, PlayerInterface, QStringLiteral("SetPosition"));

        set << QVariant::fromValue(QDBusObjectPath(trackPath)) << static_cast<qlonglong>(positionMs * 1000);

        if (bus.call(set, QDBus::Block, TimeoutMs).type() == QDBusMessage::ReplyMessage)
            return true;
    }

    // Sin pista identificable, un salto relativo a la posición actual.
    QDBusMessage relative = message(service, PlayerInterface, QStringLiteral("Seek"));

    relative << static_cast<qlonglong>((positionMs - properties.value(QStringLiteral("Position")).toLongLong() / 1000) * 1000);

    return bus.call(relative, QDBus::Block, TimeoutMs).type() == QDBusMessage::ReplyMessage;
#else
    Q_UNUSED(service)
    Q_UNUSED(positionMs)

    return false;
#endif
}

QStringList Mpris::services()
{
#if defined(PHONEBOX_HAS_DBUS)
    QDBusConnection bus = QDBusConnection::sessionBus();

    if (!bus.isConnected() || !bus.interface())
        return {};

    QStringList out;

    for (const QString &name : bus.interface()->registeredServiceNames().value())
        if (name.startsWith(Prefix))
            out.append(name);

    std::sort(out.begin(), out.end());

    return out;
#else
    return {};
#endif
}

QString Mpris::shortName(const QString &service)
{
    static const QRegularExpression suffix(QStringLiteral("\\.instance[_\\d]+$"));
    QString name = instance(service);

    name.remove(suffix);

    return name;
}
