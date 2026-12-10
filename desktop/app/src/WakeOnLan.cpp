

// own
#include <Lan.hpp>
#include <WakeOnLan.hpp>

// qt
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QThread>
#include <QUdpSocket>

namespace
{
    constexpr int RepeatDelayMs = 100;
    constexpr int Repeats = 3;

    bool isLocalBroadcast(const QHostAddress &address)
    {
        if (address == QHostAddress::Broadcast)
            return true;

        const quint32 ip = address.toIPv4Address();
        const int a = (ip >> 24) & 0xFF;
        const int b = (ip >> 16) & 0xFF;

        return a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168);
    }

    bool sendUdp(const QHostAddress &from, const QHostAddress &to, const QByteArray &packet, QString &error)
    {
        QUdpSocket socket;

        if (!socket.bind(from, 0))
        {
            error = socket.errorString();

            return false;
        }

        if (socket.writeDatagram(packet, to, WakeOnLan::Port) != packet.size())
        {
            error = socket.errorString();

            return false;
        }

        return true;
    }

    QHostAddress subnetBroadcast(const QHostAddress &address, const QHostAddress &mask) { return QHostAddress(address.toIPv4Address() | ~mask.toIPv4Address()); }
} // namespace

QByteArray WakeOnLan::buildPacket(const QByteArray &mac)
{
    QByteArray packet(6, '\xFF');

    for (int i = 0; i < 16; ++i)
        packet.append(mac);

    return packet;
}

QString WakeOnLan::formatMac(const QByteArray &mac) { return QString::fromLatin1(mac.toHex(':').toUpper()); }

bool WakeOnLan::isEligible(const QString &description, bool hasGateway, bool tunnelOrPpp, const QHostAddress &address, const QHostAddress &mask)
{
    if (tunnelOrPpp || isVpnOrContainerAdapter(description))
        return false;

    if (address.protocol() != QAbstractSocket::IPv4Protocol || mask.protocol() != QAbstractSocket::IPv4Protocol)
        return false;

    const quint32 ip = address.toIPv4Address();
    const int a = (ip >> 24) & 0xFF;
    const int b = (ip >> 16) & 0xFF;

    if (!(a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168)))
        return false;

    // /32: sin bits de equipo no hay dirección de difusión.
    if (mask.toIPv4Address() == 0xFFFFFFFFu)
        return false;

    return !Lan::shouldSkipAdapter(description, hasGateway);
}

bool WakeOnLan::isVpnOrContainerAdapter(const QString &description)
{
    // Un adaptador de VPN o de contenedor puede tener puerta de enlace igual que un conmutador externo de Hyper-V (que sí debe valer),
    // así que lo que los separa es el nombre: descripciones de Windows y nombres de interfaz de Linux y macOS.
    static const QStringList parts{"vpn", "wireguard", "wintun", "tailscale", "zerotier", "hamachi", "nordlynx", "anyconnect", "globalprotect", "pangp", "fortinet", "check point", "juniper"};

    for (const QString &part : parts)
        if (description.contains(part, Qt::CaseInsensitive))
            return true;

    // veth es "veth" más hexadecimal y nada más: un "veth\w*" más amplio también atraparía "vEthernet" de Hyper-V.
    static const QRegularExpression name(QStringLiteral("\\b(tun|tap|utun|wg)\\d*\\b|\\b(docker|virbr)\\w*|\\bveth[0-9a-f]*\\b|\\bbr-[0-9a-f]{12}\\b"), QRegularExpression::CaseInsensitiveOption);

    return name.match(description).hasMatch();
}

QStringList WakeOnLan::localMacs() { return localMacs(nics()); }

QStringList WakeOnLan::localMacs(const QList<Nic> &nics)
{
    QList<Nic> sorted = nics;

    std::stable_sort(sorted.begin(), sorted.end(), [](const Nic &a, const Nic &b) { return a.wired && !b.wired; });

    QStringList out;

    for (const Nic &nic : sorted)
    {
        const QString mac = formatMac(nic.mac);

        if (!out.contains(mac))
            out.append(mac);
    }

    return out.mid(0, MaxReportedMacs);
}

QList<WakeOnLan::Nic> WakeOnLan::nics()
{
    QList<Nic> found;

    for (const QNetworkInterface &nic : QNetworkInterface::allInterfaces())
    {
        if (!nic.flags().testFlag(QNetworkInterface::IsUp) || !nic.flags().testFlag(QNetworkInterface::IsRunning))
            continue;

        QByteArray mac;

        if (!parseMac(nic.hardwareAddress(), mac))
            continue;

        const bool tunnelOrPpp = nic.flags().testFlag(QNetworkInterface::IsLoopBack) || nic.type() == QNetworkInterface::Ppp || nic.type() == QNetworkInterface::Virtual;
        const bool gateway = Lan::hasDefaultGateway(nic.name());

        for (const QNetworkAddressEntry &entry : nic.addressEntries())
        {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol)
                continue;

            if (!isEligible(nic.humanReadableName() + QLatin1Char(' ') + nic.name(), gateway, tunnelOrPpp, entry.ip(), entry.netmask()))
                continue;

            found.append({nic.name(), entry.ip(), subnetBroadcast(entry.ip(), entry.netmask()), mac, nic.type() != QNetworkInterface::Wifi});
        }
    }

    return found;
}

QString WakeOnLan::parseArgs(const QString &args, QByteArray &mac, QHostAddress &broadcast)
{
    broadcast = QHostAddress();

    const QStringList parts = args.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);

    if (parts.isEmpty() || !parseMac(parts[0], mac))
    {
        mac.clear();

        return QStringLiteral("not a valid MAC address (use AA:BB:CC:DD:EE:FF)");
    }

    if (parts.size() > 2)
        return QStringLiteral("too many values: use the MAC address and, optionally, a broadcast address");

    if (parts.size() == 2)
    {
        // El paquete lleva la MAC del destino, así que la difusión debe quedarse en la red local: una dirección privada
        // (la de difusión de la red, como 192.168.1.255) o 255.255.255.255. Cuatro partes con puntos, porque "1" no es una IPv4 válida aquí.
        const QHostAddress address(parts[1]);

        if (parts[1].count(QLatin1Char('.')) != 3 || address.protocol() != QAbstractSocket::IPv4Protocol || !isLocalBroadcast(address))
            return QStringLiteral("not a local broadcast address (use this network's, such as 192.168.1.255, or 255.255.255.255)");

        broadcast = address;
    }

    return {};
}

bool WakeOnLan::parseMac(const QString &text, QByteArray &mac)
{
    mac.clear();

    QString hex = text.trimmed();

    hex.remove(QLatin1Char(':')).remove(QLatin1Char('-'));

    static const QRegularExpression twelve(QStringLiteral("^[0-9A-Fa-f]{12}$"));

    if (!twelve.match(hex).hasMatch())
        return false;

    const QByteArray bytes = QByteArray::fromHex(hex.toLatin1());

    if (bytes == QByteArray(6, '\x00') || bytes == QByteArray(6, '\xFF'))
        return false;

    mac = bytes;

    return true;
}

QString WakeOnLan::wake(const QString &args) { return wake(args, nics(), sendUdp); }

QString WakeOnLan::wake(const QString &args, const QList<Nic> &nics, const Sender &send)
{
    QByteArray mac;
    QHostAddress broadcast;
    const QString bad = parseArgs(args, mac, broadcast);

    if (!bad.isEmpty())
        return bad;

    if (nics.isEmpty())
        return QStringLiteral("no network interface to send from (a private LAN address is needed; Tailscale and VPN adapters do not count)");

    // Una dirección privada que no es de ninguna red de este equipo (un router podría llevarla a otra parte) también se rechaza.
    if (!broadcast.isNull() && broadcast != QHostAddress::Broadcast)
    {
        bool known = false;
        QStringList have;

        for (const Nic &nic : nics)
        {
            known = known || nic.broadcast == broadcast;

            if (!have.contains(nic.broadcast.toString()))
                have.append(nic.broadcast.toString());
        }

        if (!known)
            return QStringLiteral("%1 is not the broadcast address of any of this computer's networks (%2) or 255.255.255.255").arg(broadcast.toString(), have.join(QStringLiteral(", ")));
    }

    const QByteArray packet = buildPacket(mac);
    bool delivered = false;
    QString firstError;

    for (int round = 0; round < Repeats; ++round)
    {
        if (round > 0)
            QThread::msleep(RepeatDelayMs);

        for (const Nic &nic : nics)
        {
            const QList<QHostAddress> targets = broadcast.isNull() ? QList<QHostAddress>{nic.broadcast, QHostAddress::Broadcast} : QList<QHostAddress>{broadcast};

            for (const QHostAddress &target : targets)
            {
                QString error;

                if (send(nic.address, target, packet, error))
                    delivered = true;
                else if (firstError.isEmpty())
                    firstError = error;
            }
        }
    }

    if (delivered)
        return {};

    return firstError.isEmpty() ? QStringLiteral("no packet could be sent") : firstError;
}
