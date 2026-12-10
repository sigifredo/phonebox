

// own
#include <BrowserGuard.hpp>
#include <Lan.hpp>
#include <RequestGate.hpp>

RequestGate::RequestGate(int localPort, const QStringList &sameOrigins, UsbLink &usb, int lanPort, ConfigStore &config)
    : config_(config)
    , lanPort_(lanPort)
    , localPort_(localPort)
    , sameOrigins_(sameOrigins)
    , usb_(usb)
{
}

RequestGate::Decision RequestGate::check(const HttpRequest &request)
{
    const QString origin = request.header(QStringLiteral("origin"));
    const QString authorization = request.header(QStringLiteral("authorization"));

    if (request.localPort == usb_.port() && request.isTls)
    {
        // El teléfono por USB: solo con la clave de su app y solo las rutas que usa.
        const UsbLink::Access access = usb_.authorize(request.method, request.path, origin, authorization);

        if (access != UsbLink::Access::Allowed)
            return {access == UsbLink::Access::Unauthorized ? 401 : 403};

        return {};
    }

    if (lanPort_ > 0 && request.localPort == lanPort_ && request.isTls)
    {
        // La clave del teléfono abre la API del panel; la de webhooks, solo los webhooks (en un encabezado o en ?token=).
        const Lan::Access access = Lan::authorize(config_.get().value(QStringLiteral("lan")).toObject(), request.method, request.path, origin, authorization, request.queryValue(QStringLiteral("token")));

        if (access == Lan::Access::Denied)
            return {403};

        return {};
    }

    const QString host = request.header(QStringLiteral("host")).section(QLatin1Char(':'), 0, 0);

    if ((host != QLatin1String("127.0.0.1") && host != QLatin1String("localhost")) || (!origin.isEmpty() && !sameOrigins_.contains(origin)) || isBridgePath(request.path) || BrowserGuard::isForeign(request.header(QStringLiteral("sec-fetch-site")), request.header(QStringLiteral("sec-fetch-mode")), request.method, request.path))
        return {403};

    return {};
}

bool RequestGate::isBridgePath(const QString &path) { return Lan::underPath(path, QStringLiteral("/api/bridge")) && path.compare(QStringLiteral("/api/bridge/notification/test"), Qt::CaseInsensitive) != 0; }

int RequestGate::localPort() const { return localPort_; }

bool RequestGate::phoneAllowed(int port, bool isTls, const QString &method, const QString &path, const QString &origin, const QString &authorization) const
{
    if (!isTls)
        return false;

    if (port == usb_.port())
        return usb_.authorize(method, path, origin, authorization) == UsbLink::Access::Allowed;

    if (lanPort_ > 0 && port == lanPort_)
        return Lan::authorize(config_.get().value(QStringLiteral("lan")).toObject(), method, path, origin, authorization, {}) == Lan::Access::Phone;

    return false;
}

QString RequestGate::transport(int port) const
{
    if (port == usb_.port())
        return QStringLiteral("USB");

    return port == localPort_ ? QStringLiteral("local") : QStringLiteral("Wi-Fi");
}
