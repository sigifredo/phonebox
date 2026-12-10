

// own
#include <UsbLink.hpp>
#include <Lan.hpp>

// qt
#include <QMutexLocker>
#include <QRegularExpression>
#include <QTcpServer>

const QString UsbLink::KeyUri = QStringLiteral("content://net.oxog.phonebox.deskpanel.usb/key");
const QString UsbLink::Package = QStringLiteral("net.oxog.phonebox.deskpanel");
const QString UsbLink::PinUri = QStringLiteral("content://net.oxog.phonebox.deskpanel.usb/pin");

UsbLink::UsbLink(int port, const QString &pin)
    : pin_(pin)
    , port_(port)
{
}

bool UsbLink::allowed(const QString &method, const QString &path)
{
    return Lan::allowedOverLan(path) || (method == QLatin1String("GET") && (path.compare(QStringLiteral("/api/pair"), Qt::CaseInsensitive) == 0 || path.compare(QStringLiteral("/api/proxy"), Qt::CaseInsensitive) == 0));
}

UsbLink::Access UsbLink::authorize(const QString &method, const QString &path, const QString &origin, const QString &authorization)
{
    // La app del teléfono hace estas peticiones, nunca una página web.
    if (!origin.isEmpty())
        return Access::Forbidden;

    QMutexLocker locker(&lock_);
    bool known = false;

    // Se comparan todas las claves, para que el tiempo no diga nada.
    for (const QString &key : std::as_const(keys_))
        known = Lan::matches(authorization, key) || known;

    if (!known)
    {
        unknownKey_ = true;

        return Access::Unauthorized;
    }

    return allowed(method, path) ? Access::Allowed : Access::Forbidden;
}

void UsbLink::forget(const QString &serial)
{
    QMutexLocker locker(&lock_);

    keys_.remove(serial);
}

int UsbLink::freeLoopbackPort()
{
    QTcpServer probe;

    if (!probe.listen(QHostAddress::LocalHost, 0))
        return 0;

    return probe.serverPort();
}

bool UsbLink::hasKey(const QString &serial) const
{
    QMutexLocker locker(&lock_);

    return keys_.contains(serial);
}

bool UsbLink::ownsKeyProvider(const QString &dumpsys)
{
    static const QRegularExpression owned(QStringLiteral("^\\s*\\[net\\.oxog\\.phonebox\\.deskpanel\\.usb\\]:\\s*\\r?\\n\\s*Provider\\{[0-9a-f]+ net\\.oxog\\.phonebox\\.deskpanel/(?:\\.|net\\.oxog\\.phonebox\\.deskpanel\\.)UsbKeyProvider\\}"), QRegularExpression::MultilineOption);

    return owned.match(dumpsys).hasMatch();
}

QString UsbLink::parseKey(const QString &output)
{
    static const QRegularExpression row(QStringLiteral("\\bkey=([A-Za-z0-9_-]{32,128})\\s*$"), QRegularExpression::MultilineOption);

    return row.match(output).captured(1);
}

QString UsbLink::parseVersionName(const QString &output)
{
    static const QRegularExpression version(QStringLiteral("versionName=([0-9][0-9A-Za-z.+-]{0,30})"));

    return version.match(output).captured(1);
}

QString UsbLink::pin() const { return pin_; }

int UsbLink::port() const { return port_; }

void UsbLink::retain(const QSet<QString> &serials)
{
    QMutexLocker locker(&lock_);

    for (auto it = keys_.begin(); it != keys_.end();)
        it = serials.contains(it.key()) ? std::next(it) : keys_.erase(it);
}

void UsbLink::setKey(const QString &serial, const QString &key)
{
    QMutexLocker locker(&lock_);

    keys_.insert(serial, key);
}

bool UsbLink::takeUnknownKey()
{
    QMutexLocker locker(&lock_);
    const bool taken = unknownKey_;

    unknownKey_ = false;

    return taken;
}
