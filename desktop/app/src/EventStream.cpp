

// own
#include <EventStream.hpp>

// qt
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>

#define CLASS_NAME "EventStream"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"

EventStream::EventStream(const HttpRequest &request, HttpResponder responder, PushStore &push, RequestGate &gate, StateBuilder state, QObject *parent)
    : QObject(parent)
    , authorization_(request.header(QStringLiteral("authorization")))
    , device_(request.header(QStringLiteral("x-phonebox-device")))
    , gate_(gate)
    , method_(request.method)
    , origin_(request.header(QStringLiteral("origin")))
    , path_(request.path)
    , phone_(request.headers.contains(QStringLiteral("x-phonebox-app")))
    , port_(request.localPort)
    , push_(push)
    , responder_(responder)
    , seq_(push.seq())
    , state_(std::move(state))
    , tls_(request.isTls)
{
    PHONEBOX_INFO() << QStringLiteral("flujo abierto (%1, %2)").arg(phone_ ? QStringLiteral("teléfono") : QStringLiteral("otro cliente"), via());

    timer_.setSingleShot(true);

    connect(&timer_, &QTimer::timeout, this, &EventStream::tick);
    connect(&push_, &PushStore::emitted, this, &EventStream::deliverEvents);
    connect(responder_.connection(), &HttpConnection::closed, this, [this]
            {
                PHONEBOX_INFO() << QStringLiteral("flujo cerrado (%1)").arg(via());
                emit finished();
                deleteLater();
            });

    responder_.beginStream();
    sendState();
    scheduleNextSecond();
}

bool EventStream::isPhone() const { return phone_; }

void EventStream::sendSpectrum(const QList<int> &bands)
{
    if (!responder_.isOpen())
        return;

    QJsonArray values;

    for (const int band : bands)
        values.append(band);

    send(QStringLiteral("spectrum"), QJsonObject{{"b", values}});
}

void EventStream::setWork(std::function<QJsonObject()> work) { work_ = std::move(work); }

QString EventStream::via() const { return gate_.transport(port_); }

void EventStream::scheduleNextSecond()
{
    // El siguiente segundo entero, el mismo para todos los flujos.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    timer_.start(static_cast<int>(qMax<qint64>(5, (now / 1000 + 1) * 1000 - now)));
}

void EventStream::send(const QString &name, const QJsonObject &data) { responder_.write(QStringLiteral("event: %1\ndata: ").arg(name).toUtf8() + QJsonDocument(data).toJson(QJsonDocument::Compact) + "\n\n"); }

void EventStream::sendState() { send(QStringLiteral("state"), state_(device_)); }

void EventStream::deliverEvents()
{
    if (!responder_.isOpen())
        return;

    for (const PushStore::Event &event : push_.since(seq_))
    {
        if (PushStore::reaches(event, device_))
            send(QStringLiteral("event"), PushStore::toJson(event));

        seq_ = event.seq;
    }
}

void EventStream::tick()
{
    if (!responder_.isOpen())
        return;

    // El puerto local no lleva clave; los del teléfono sí, y una clave revocada termina el flujo.
    if ((port_ != gate_.localPort()) && !gate_.phoneAllowed(port_, tls_, method_, path_, origin_, authorization_))
    {
        responder_.close();

        return;
    }

    deliverEvents();
    sendState();

    // El trabajo cambia despacio: cada dos segundos, y solo se manda si cambió.
    if (work_ && ticks_++ % 2 == 0)
    {
        const QByteArray json = QJsonDocument(work_()).toJson(QJsonDocument::Compact);

        if (json != lastWork_)
        {
            lastWork_ = json;
            responder_.write(QByteArrayLiteral("event: work\ndata: ") + json + "\n\n");
        }
    }

    scheduleNextSecond();
}
