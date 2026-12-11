

#ifndef HTTPCONNECTION_HPP
#define HTTPCONNECTION_HPP

// own
#include <HttpRequest.hpp>
#include <HttpResponse.hpp>

// qt
#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QTimer>

// std
#include <functional>

class HttpConnection;
class QTcpSocket;

/**
 * @brief Quien contesta una petición: se puede copiar y guardar, y sigue siendo válido aunque la conexión se cierre.
 *
 * Una respuesta normal se manda con send(). Un flujo de eventos (SSE) empieza con beginStream() y sigue con write() hasta que el
 * cliente se desconecta (`connection()->closed()`).
 */
class HttpResponder
{
public:
    HttpResponder() = default;
    explicit HttpResponder(HttpConnection *connection);

    /// @brief Empieza una respuesta `text/event-stream` que no termina.
    void beginStream();

    /// @brief Cierra la conexión.
    void close();

    /// @brief La conexión, o nulo si ya se cerró.
    HttpConnection *connection() const;

    bool isOpen() const;

    /// @brief Contesta y deja la conexión lista para la siguiente petición.
    void send(const HttpResponse &response);

    /// @brief Convierte la petición en un WebSocket (la cabecera `Sec-WebSocket-Key` ya validada): @p onText recibe cada mensaje de texto.
    void upgradeWebSocket(const QString &key, std::function<void(const QString &)> onText);

    /// @brief Escribe en el flujo abierto con beginStream().
    void write(const QByteArray &data);

private:
    QPointer<HttpConnection> connection_;
};

/**
 * @brief Una conexión HTTP/1.1 (en claro o TLS): lee peticiones, las entrega al manejador y escribe las respuestas.
 *
 * Mantiene la conexión abierta entre peticiones. Rechaza cabeceras de más de 16 KB, cuerpos de más de 32 MB y el cuerpo por
 * trozos (`Transfer-Encoding: chunked`, que el teléfono nunca usa). Cierra la conexión tras 30 s sin actividad, salvo en un flujo.
 */
class HttpConnection : public QObject
{
    Q_OBJECT

public:
    using Handler = std::function<void(const HttpRequest &, HttpResponder)>;

    HttpConnection(QTcpSocket *socket, bool tls, Handler handler, QObject *parent = nullptr);

    static constexpr int IdleMs = 30000;
    static constexpr int MaxBodyBytes = 32 * 1024 * 1024;
    static constexpr int MaxHeaderBytes = 16 * 1024;

    void beginStream();

    /// @brief Cierra la conexión y avisa con `closed()`.
    void close();

    bool isStream() const;
    void send(const HttpResponse &response);
    void upgradeWebSocket(const QString &key, std::function<void(const QString &)> onText);
    void write(const QByteArray &data);

signals:
    /// @brief El cliente se fue (o se cerró la conexión).
    void closed();

private:
    QByteArray buffer_;
    bool busy_ = false;
    bool closeAfter_ = false;
    Handler handler_;
    QTimer idle_;
    QTcpSocket *socket_;
    bool stream_ = false;
    std::function<void(const QString &)> text_;
    bool tls_;

    void parse();
    void parseFrames();
    void reply(int status, const QString &message);

private slots:
    void onReadyRead();
};

#endif
