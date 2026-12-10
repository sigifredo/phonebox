

// own
#include <HttpServer.hpp>

// qt
#include <QSslServer>
#include <QSslSocket>

#define CLASS_NAME "HttpServer"
#define PHONEBOX_WARNING() qWarning().noquote() << "[" CLASS_NAME "]"

HttpServer::HttpServer(HttpConnection::Handler handler, QObject *parent)
    : QObject(parent)
    , handler_(std::move(handler))
{
}

QString HttpServer::errorString() const { return server_ ? server_->errorString() : QString(); }

bool HttpServer::listen(const QHostAddress &address, quint16 port, const QSslConfiguration *tls)
{
    if (tls != nullptr)
    {
        auto *ssl = new QSslServer(this);

        ssl->setSslConfiguration(*tls);

        connect(ssl, &QSslServer::errorOccurred, this, [](QSslSocket *, QAbstractSocket::SocketError error) { PHONEBOX_WARNING() << "TLS:" << error; });
        server_ = ssl;
        tls_ = true;
    }
    else
    {
        server_ = new QTcpServer(this);
    }

    // Con TLS la conexión solo es útil cuando el apretón de manos terminó.
    connect(server_, &QTcpServer::pendingConnectionAvailable, this, &HttpServer::onConnection);

    return server_->listen(address, port);
}

quint16 HttpServer::port() const { return server_ ? server_->serverPort() : 0; }

void HttpServer::onConnection()
{
    while (QTcpSocket *socket = server_->nextPendingConnection())
        new HttpConnection(socket, tls_, handler_, this);
}
