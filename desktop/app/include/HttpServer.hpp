

#ifndef HTTPSERVER_HPP
#define HTTPSERVER_HPP

// own
#include <HttpConnection.hpp>

// qt
#include <QHostAddress>
#include <QObject>
#include <QSslConfiguration>
#include <QTcpServer>

/**
 * @brief Escucha en un puerto, en claro o con TLS, y entrega cada petición al manejador.
 *
 * Un servidor propio sobre `QTcpServer` y `QSslServer`: el agente solo necesita HTTP/1.1 con SSE y decidir por puerto quién pasa.
 */
class HttpServer : public QObject
{
    Q_OBJECT

public:
    explicit HttpServer(HttpConnection::Handler handler, QObject *parent = nullptr);

    /// @brief Escucha en @p address:@p port (0 elige un puerto libre). Con @p tls, las conexiones llevan TLS con esa identidad. false si no pudo.
    bool listen(const QHostAddress &address, quint16 port, const QSslConfiguration *tls = nullptr);

    QString errorString() const;

    quint16 port() const;

private slots:
    void onConnection();

private:
    HttpConnection::Handler handler_;
    QTcpServer *server_ = nullptr;
    bool tls_ = false;
};

#endif
