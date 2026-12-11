

// own
#include <BeaconAnnouncer.hpp>

// qt
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QUdpSocket>

#define CLASS_NAME "BeaconAnnouncer"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"

namespace
{
    const QHostAddress &group()
    {
        static const QHostAddress address(QStringLiteral("239.255.42.100"));

        return address;
    }

    bool usable(const QNetworkInterface &interface)
    {
        const auto flags = interface.flags();

        return flags.testFlag(QNetworkInterface::IsUp) && flags.testFlag(QNetworkInterface::IsRunning) && flags.testFlag(QNetworkInterface::CanMulticast) && !flags.testFlag(QNetworkInterface::IsLoopBack);
    }
} // namespace

BeaconAnnouncer::BeaconAnnouncer(const QString &name, quint16 tcpPort, const QString &fingerprint, QObject *parent)
    : QObject(parent)
    , fingerprint_(fingerprint)
    , name_(name)
    , tcpPort_(tcpPort)
{
    timer_.setInterval(IntervalMs);
    connect(&timer_, &QTimer::timeout, this, &BeaconAnnouncer::send);
}

BeaconAnnouncer::~BeaconAnnouncer() { stop(); }

QByteArray BeaconAnnouncer::encode(const QString &name, quint16 tcpPort, const QString &fingerprint)
{
    return QJsonDocument(QJsonObject{{"app", "phonebox"}, {"fp", fingerprint}, {"name", name.left(60)}, {"port", static_cast<int>(tcpPort)}, {"v", 1}}).toJson(QJsonDocument::Compact);
}

void BeaconAnnouncer::setUdpPort(quint16 port) { udpPort_ = port; }

QString BeaconAnnouncer::start()
{
    if (socket_ != nullptr)
        return {};

    // Solo envía: un PC no necesita oír a los demás. El puerto de origen lo elige el sistema.
    socket_ = new QUdpSocket(this);
    socket_->setSocketOption(QAbstractSocket::MulticastTtlOption, 1);

    if (!socket_->bind(QHostAddress::AnyIPv4, 0))
    {
        const QString reason = socket_->errorString();

        delete socket_;
        socket_ = nullptr;

        return reason;
    }

    timer_.start();
    send();
    PHONEBOX_INFO() << "anunciando este PC en la red";

    return {};
}

void BeaconAnnouncer::stop()
{
    timer_.stop();

    if (socket_ != nullptr)
    {
        socket_->close();
        delete socket_;
        socket_ = nullptr;
    }
}

void BeaconAnnouncer::send()
{
    if (socket_ == nullptr)
        return;

    const QByteArray datagram = encode(name_, tcpPort_, fingerprint_);

    for (const QNetworkInterface &interface : QNetworkInterface::allInterfaces())
    {
        if (!usable(interface))
            continue;

        socket_->setMulticastInterface(interface);
        socket_->writeDatagram(datagram, group(), udpPort_);
    }
}
