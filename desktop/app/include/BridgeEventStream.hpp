

#ifndef BRIDGEEVENTSTREAM_HPP
#define BRIDGEEVENTSTREAM_HPP

// own
#include <BridgeStream.hpp>
#include <HttpConnection.hpp>
#include <HttpRequest.hpp>
#include <RequestGate.hpp>

// qt
#include <QObject>
#include <QTimer>

// std
#include <functional>

/**
 * @brief El flujo del puente (`GET /api/bridge/stream`, SSE) de un teléfono: los eventos que causaron otros aparatos.
 *
 * Termina cuando el teléfono se va, el puente se apaga o su clave deja de valer; lo comprueba cada 500 ms. Manda un comentario `: ping` cada 15 s
 * para que una conexión muerta se note. Se destruye cuando el cliente se va.
 */
class BridgeEventStream : public QObject
{
    Q_OBJECT

public:
    /// @brief @p allowed dice si el puente sigue encendido.
    BridgeEventStream(const HttpRequest &request, HttpResponder responder, BridgeStream &bridge, RequestGate &gate, std::function<bool()> allowed, QObject *parent = nullptr);

private:
    std::function<bool()> allowed_;
    QString authorization_;
    BridgeStream &bridge_;
    QString device_;
    RequestGate &gate_;
    QString method_;
    qint64 nextPing_ = 0;
    QString origin_;
    QString path_;
    quint16 port_;
    HttpResponder responder_;
    qint64 seq_ = 0;
    bool tls_;
    QTimer watchTimer_;

    bool open() const;

private slots:
    void deliver();
    void watch();
};

#endif
