

#ifndef EVENTSTREAM_HPP
#define EVENTSTREAM_HPP

// own
#include <HttpConnection.hpp>
#include <HttpRequest.hpp>
#include <PushStore.hpp>
#include <RequestGate.hpp>

// qt
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QTimer>

// std
#include <functional>

/**
 * @brief El flujo de eventos (`GET /api/stream`, SSE) de un teléfono.
 *
 * Manda `event: state` cada segundo entero (el teléfono da la conexión por muerta tras 8 s sin datos) y `event: event` en cuanto
 * ocurre un evento. En cada vuelta vuelve a preguntar a la puerta si la clave sigue valiendo, así que una clave revocada (clave Wi-Fi
 * nueva, Wi-Fi apagado, teléfono desconectado) termina el flujo. Se destruye cuando el cliente se va.
 */
class EventStream : public QObject
{
    Q_OBJECT

public:
    using StateBuilder = std::function<QJsonObject(const QString &device)>;

    EventStream(const HttpRequest &request, HttpResponder responder, PushStore &push, RequestGate &gate, StateBuilder state, QObject *parent = nullptr);

    /// @brief true si lo abrió la app del teléfono (manda `X-PhoneBox-App`).
    bool isPhone() const;

    /// @brief Manda las bandas del espectro como evento `spectrum`.
    void sendSpectrum(const QList<int> &bands);

    /// @brief Lo que se manda como evento `work` (sesiones, GitHub...) cada dos segundos y solo cuando cambia.
    void setWork(std::function<QJsonObject()> work);

    QString via() const;

signals:
    /// @brief El cliente se fue o la puerta lo cerró.
    void finished();

private:
    QString authorization_;
    QString device_;
    RequestGate &gate_;
    QByteArray lastWork_;
    QString method_;
    QString origin_;
    QString path_;
    bool phone_;
    quint16 port_;
    PushStore &push_;
    HttpResponder responder_;
    qint64 seq_;
    StateBuilder state_;
    int ticks_ = 0;
    QTimer timer_;
    bool tls_;
    std::function<QJsonObject()> work_;

    void scheduleNextSecond();
    void send(const QString &name, const QJsonObject &data);
    void sendState();

private slots:
    void deliverEvents();
    void tick();
};

#endif
