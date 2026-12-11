

// own
#include <Lan.hpp>

// qt
#include <QFile>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QStringList>

namespace
{
    constexpr const char *CopilotEndpoint = "/api/hooks/copilot/permission";

    /// @brief Compara dos textos tardando lo mismo aunque difieran en el primer carácter.
    bool constantTimeEquals(const QByteArray &a, const QByteArray &b)
    {
        int diff = a.size() ^ b.size();

        for (qsizetype i = 0; i < b.size(); ++i)
            diff |= static_cast<unsigned char>(a.size() > i ? a[i] : 0) ^ static_cast<unsigned char>(b[i]);

        return diff == 0;
    }

    /// @brief El puente de Copilot: registrar (el destino), leer y cancelar por id. `/history` queda local.
    bool isCopilotBridge(const QString &path)
    {
        if (path.compare(QLatin1String(CopilotEndpoint), Qt::CaseInsensitive) == 0)
            return true;

        if (!Lan::underPath(path, QLatin1String(CopilotEndpoint)))
            return false;

        const QString id = path.mid(QLatin1String(CopilotEndpoint).size() + 1);

        return !id.isEmpty() && !id.contains(QLatin1Char('/')) && id.compare(QStringLiteral("history"), Qt::CaseInsensitive) != 0;
    }
} // namespace

QStringList Lan::addresses()
{
    QStringList lan;
    QStringList tailscale;

    for (const QNetworkInterface &nic : QNetworkInterface::allInterfaces())
    {
        if (!nic.flags().testFlag(QNetworkInterface::IsUp) || !nic.flags().testFlag(QNetworkInterface::IsRunning) || nic.flags().testFlag(QNetworkInterface::IsLoopBack))
            continue;

        const QString description = nic.humanReadableName() + QLatin1Char(' ') + nic.name();
        const bool isTailscale = description.contains(QStringLiteral("Tailscale"), Qt::CaseInsensitive);

        if (!isTailscale && shouldSkipAdapter(description, hasDefaultGateway(nic.name())))
            continue;

        for (const QNetworkAddressEntry &entry : nic.addressEntries())
        {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol)
                continue;

            const quint32 ip = entry.ip().toIPv4Address();
            const int a = (ip >> 24) & 0xFF;
            const int b = (ip >> 16) & 0xFF;

            if (a == 100 && b >= 64 && b <= 127)
                tailscale.append(entry.ip().toString());
            else if (a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168))
                lan.append(entry.ip().toString());
        }
    }

    QStringList all = lan + tailscale;

    all.removeDuplicates();

    return all;
}

bool Lan::allowedOverLan(const QString &path)
{
    static const QStringList exact = {
        "/api/controls/spotify/state", "/api/controls/spotify/library", "/api/controls/plex/state", "/api/controls/state", "/api/controls/levels", "/api/controls/listen",
        "/api/stocks", "/api/stocks/minutes", "/api/guba", "/api/lyrics", "/api/wallpaper", "/api/font", "/api/llamaswap",
        "/api/mqtt/status", "/api/klipper", "/api/github-stars", "/api/bambu", "/api/octoprint", "/api/websites",
        "/api/trello", "/api/trello/open", "/api/computer-time", "/api/app/apk", "/api/dictate",
        "/api/steam/library", "/api/steam/cover", "/api/steam/launch", "/api/camera", "/api/spectrum", "/api/steam", "/api/steam/avatar",
        "/api/slack", "/api/slack/refresh", "/api/pair/claim", "/api/pair/request", "/api/pair/poll", "/api/wake/macs", "/api/bridge/clipboard", "/api/bridge/stream", "/api/bridge/notification"};

    static const QStringList prefixes = {
        "/api/controls/spotify/action", "/api/controls/plex/action", "/api/controls/radio-logo", "/api/controls/command", "/api/controls/obs",
        "/api/state", "/api/config", "/api/art", "/api/media", "/api/volume", "/api/quotas", "/api/mqtt/action",
        "/api/work", "/api/procs", "/api/run", "/api/apps", "/api/shortcuts/icon", "/api/sound", "/api/console",
        "/api/widget", "/api/calendar", "/api/feeds", "/api/photos", "/api/docker", "/api/obs", "/api/discord",
        "/api/batteries", "/api/clipboard", "/api/ha/states", "/api/ha/toggle", "/api/approvals", "/api/rules/pause",
        "/api/phone/battery", "/api/stream", "/api/trackpad"};

    for (const QString &item : exact)
        if (path.compare(item, Qt::CaseInsensitive) == 0)
            return true;

    for (const QString &item : prefixes)
        if (underPath(path, item))
            return true;

    return isWebhook(path);
}

Lan::Access Lan::authorize(const QJsonObject &lan, const QString &method, const QString &path, const QString &origin, const QString &authorization, const QString &queryToken)
{
    if (!lan.value(QStringLiteral("enabled")).toBool() || !origin.isEmpty() || !allowedOverLan(path))
        return Access::Denied;

    const QString token = lan.value(QStringLiteral("token")).toString();
    const QString webhookToken = lan.value(QStringLiteral("webhookToken")).toString();

    // Con la misma clave en las dos, quien manda webhooks también tendría la del teléfono: no se confía en ella como clave del teléfono.
    const bool shared = token == webhookToken;

    if (!shared && !token.isEmpty() && matches(authorization, token))
        return Access::Phone;

    if (isWebhook(path) && !webhookToken.isEmpty() && (matches(authorization, webhookToken) || matchesQuery(queryToken, webhookToken)))
        return Access::Webhook;

    if (isPairingClaim(method, path))
        return Access::PairingClaim;

    return Access::Denied;
}

bool Lan::hasDefaultGateway(const QString &name)
{
#ifdef Q_OS_LINUX
    // /proc/net/route: Iface Destination Gateway Flags ...; la ruta por defecto tiene destino 00000000.
    QFile file(QStringLiteral("/proc/net/route"));

    if (!file.open(QIODevice::ReadOnly))
        return false;

    const QList<QByteArray> lines = file.readAll().split('\n');

    for (qsizetype i = 1; i < lines.size(); ++i)
    {
        const QList<QByteArray> cols = lines[i].simplified().split(' ');

        if (cols.size() > 2 && QString::fromLatin1(cols[0]) == name && cols[1] == "00000000" && cols[2] != "00000000")
            return true;
    }

    return false;
#else
    Q_UNUSED(name)

    return false;
#endif
}

bool Lan::isPairingClaim(const QString &method, const QString &path)
{
    // Las tres rutas del emparejamiento que el teléfono usa sin clave: el código del QR, o la solicitud con su consulta.
    return method == QLatin1String("POST") && (path.compare(QStringLiteral("/api/pair/claim"), Qt::CaseInsensitive) == 0 || path.compare(QStringLiteral("/api/pair/request"), Qt::CaseInsensitive) == 0 || path.compare(QStringLiteral("/api/pair/poll"), Qt::CaseInsensitive) == 0);
}

bool Lan::isWebhook(const QString &path)
{
    return underPath(path, QStringLiteral("/api/push")) || underPath(path, QStringLiteral("/api/notify")) || underPath(path, QStringLiteral("/api/goto")) || underPath(path, QStringLiteral("/api/refresh")) || isCopilotBridge(path);
}

bool Lan::matches(const QString &header, const QString &token)
{
    if (!header.startsWith(QStringLiteral("Bearer ")))
        return false;

    return constantTimeEquals(header.mid(7).toUtf8(), token.toUtf8());
}

bool Lan::matchesQuery(const QString &given, const QString &token) { return !given.isEmpty() && constantTimeEquals(given.toUtf8(), token.toUtf8()); }

bool Lan::shouldSkipAdapter(const QString &description, bool hasIpv4Gateway)
{
    if (hasIpv4Gateway)
        return false;

    for (const char *part : {"Virtual", "vEthernet", "Hyper-V", "WSL", "VMware", "Bluetooth"})
        if (description.contains(QLatin1String(part), Qt::CaseInsensitive))
            return true;

    return false;
}

bool Lan::underPath(const QString &path, const QString &prefix)
{
    if (path.compare(prefix, Qt::CaseInsensitive) == 0)
        return true;

    return path.size() > prefix.size() && path.startsWith(prefix, Qt::CaseInsensitive) && path[prefix.size()] == QLatin1Char('/');
}
