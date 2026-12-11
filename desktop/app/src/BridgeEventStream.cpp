

// own
#include <BridgeApi.hpp>
#include <BridgeEventStream.hpp>

// qt
#include <QDateTime>

namespace
{
    constexpr int PingMs = 15000;
    constexpr int WatchMs = 500;
} // namespace

BridgeEventStream::BridgeEventStream(const HttpRequest &request, HttpResponder responder, BridgeStream &bridge, RequestGate &gate, std::function<bool()> allowed, QObject *parent)
    : QObject(parent)
    , allowed_(std::move(allowed))
    , authorization_(request.header(QStringLiteral("authorization")))
    , bridge_(bridge)
    , device_(BridgeApi::deviceId(request.header(QStringLiteral("x-phonebox-device"))))
    , gate_(gate)
    , method_(request.method)
    , origin_(request.header(QStringLiteral("origin")))
    , path_(request.path)
    , port_(request.localPort)
    , responder_(responder)
    , tls_(request.isTls)
{
    responder_.beginStream();

    const BridgeStream::Resumed resumed = bridge_.resume(BridgeStream::lastEventId(request.headers.contains(QStringLiteral("last-event-id")) ? QStringList{request.header(QStringLiteral("last-event-id"))} : QStringList()), device_);

    seq_ = resumed.start;
    nextPing_ = QDateTime::currentMSecsSinceEpoch() + PingMs;

    // Lo primero es un comentario: el teléfono ve que la conexión está arriba.
    responder_.write(": ping\n\n");

    for (const BridgeStream::Event &event : resumed.replay)
        if (bridge_.stillQueued(event.seq))
            responder_.write(BridgeStream::frame(event));

    connect(&bridge_, &BridgeStream::emitted, this, &BridgeEventStream::deliver);
    connect(responder_.connection(), &HttpConnection::closed, this, &QObject::deleteLater);

    watchTimer_.setInterval(WatchMs);
    connect(&watchTimer_, &QTimer::timeout, this, &BridgeEventStream::watch);
    watchTimer_.start();
}

bool BridgeEventStream::open() const { return allowed_() && gate_.phoneAllowed(port_, tls_, method_, path_, origin_, authorization_); }

void BridgeEventStream::deliver()
{
    if (!responder_.isOpen())
        return;

    for (const BridgeStream::Event &event : bridge_.since(seq_, device_))
    {
        if (!open())
        {
            responder_.close();

            return;
        }

        if (bridge_.stillQueued(event.seq))
            responder_.write(BridgeStream::frame(event));

        seq_ = event.seq;
    }
}

void BridgeEventStream::watch()
{
    if (!responder_.isOpen())
        return;

    // El puente apagado o una clave revocada terminan el flujo.
    if (!open())
    {
        responder_.close();

        return;
    }

    deliver();

    if (QDateTime::currentMSecsSinceEpoch() >= nextPing_)
    {
        responder_.write(": ping\n\n");
        nextPing_ = QDateTime::currentMSecsSinceEpoch() + PingMs;
    }
}
