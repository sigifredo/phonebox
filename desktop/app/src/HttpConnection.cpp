

// own
#include <HttpConnection.hpp>

// qt
#include <QHostAddress>
#include <QTcpSocket>
#include <QUrl>

HttpResponder::HttpResponder(HttpConnection *connection)
    : connection_(connection)
{
}

void HttpResponder::beginStream()
{
    if (connection_)
        connection_->beginStream();
}

void HttpResponder::close()
{
    if (connection_)
        connection_->close();
}

HttpConnection *HttpResponder::connection() const { return connection_; }

bool HttpResponder::isOpen() const { return connection_ != nullptr; }

void HttpResponder::send(const HttpResponse &response)
{
    if (connection_)
        connection_->send(response);
}

void HttpResponder::write(const QByteArray &data)
{
    if (connection_)
        connection_->write(data);
}

HttpConnection::HttpConnection(QTcpSocket *socket, bool tls, Handler handler, QObject *parent)
    : QObject(parent)
    , handler_(std::move(handler))
    , socket_(socket)
    , tls_(tls)
{
    socket_->setParent(this);
    socket_->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    idle_.setSingleShot(true);
    idle_.setInterval(IdleMs);

    connect(&idle_, &QTimer::timeout, this, &HttpConnection::close);
    connect(socket_, &QTcpSocket::readyRead, this, &HttpConnection::onReadyRead);
    connect(socket_, &QTcpSocket::disconnected, this, &HttpConnection::close);

    idle_.start();

    // Con TLS, los datos pueden haber llegado antes de enganchar la señal.
    if (socket_->bytesAvailable() > 0)
        QMetaObject::invokeMethod(this, &HttpConnection::onReadyRead, Qt::QueuedConnection);
}

void HttpConnection::beginStream()
{
    if (!busy_ || stream_)
        return;

    stream_ = true;
    idle_.stop();
    socket_->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\nX-Accel-Buffering: no\r\nX-Frame-Options: DENY\r\nConnection: close\r\n\r\n");
    socket_->flush();
}

void HttpConnection::close()
{
    if (socket_ == nullptr)
        return;

    QTcpSocket *socket = socket_;

    socket_ = nullptr;
    idle_.stop();
    socket->disconnect(this);

    if (socket->state() != QAbstractSocket::UnconnectedState)
        socket->disconnectFromHost();

    emit closed();
    deleteLater();
}

bool HttpConnection::isStream() const { return stream_; }

void HttpConnection::send(const HttpResponse &response)
{
    if (socket_ == nullptr || stream_ || !busy_)
        return;

    QByteArray head = QStringLiteral("HTTP/1.1 %1 %2\r\n").arg(response.status).arg(HttpResponse::reason(response.status)).toLatin1();

    if (!response.contentType.isEmpty())
        head += "Content-Type: " + response.contentType.toLatin1() + "\r\n";

    head += "Content-Length: " + QByteArray::number(response.body.size()) + "\r\n";
    head += "Cache-Control: no-store\r\n";
    head += "X-Frame-Options: DENY\r\n";
    head += closeAfter_ ? "Connection: close\r\n" : "Connection: keep-alive\r\n";

    for (const auto &header : response.headers)
        head += header.first.toLatin1() + ": " + header.second.toUtf8() + "\r\n";

    head += "\r\n";
    socket_->write(head);
    socket_->write(response.body);
    busy_ = false;

    if (closeAfter_)
    {
        socket_->flush();
        close();

        return;
    }

    idle_.start();

    // Una petición que llegó mientras se contestaba la anterior.
    if (!buffer_.isEmpty())
        QMetaObject::invokeMethod(this, &HttpConnection::parse, Qt::QueuedConnection);
}

void HttpConnection::write(const QByteArray &data)
{
    if (socket_ == nullptr || !stream_)
        return;

    socket_->write(data);
    socket_->flush();
}

void HttpConnection::parse()
{
    while (socket_ != nullptr && !busy_)
    {
        const qsizetype end = buffer_.indexOf("\r\n\r\n");

        if (end < 0)
        {
            if (buffer_.size() > MaxHeaderBytes)
                reply(431, QStringLiteral("headers too large"));

            return;
        }

        if (end > MaxHeaderBytes)
        {
            reply(431, QStringLiteral("headers too large"));

            return;
        }

        const QList<QByteArray> lines = buffer_.left(end).split('\n');
        const QList<QByteArray> start = lines.first().trimmed().split(' ');

        if (start.size() < 3 || !start[2].startsWith("HTTP/1."))
        {
            reply(400, QStringLiteral("bad request"));

            return;
        }

        HttpRequest request;

        request.isTls = tls_;
        request.localPort = socket_->localPort();
        request.method = QString::fromLatin1(start[0]).toUpper();

        for (qsizetype i = 1; i < lines.size(); ++i)
        {
            const QByteArray line = lines[i].trimmed();
            const qsizetype colon = line.indexOf(':');

            if (colon > 0)
                request.headers.insert(QString::fromLatin1(line.left(colon)).trimmed().toLower(), QString::fromUtf8(line.mid(colon + 1)).trimmed());
        }

        if (request.headers.value(QStringLiteral("transfer-encoding")).contains(QStringLiteral("chunked"), Qt::CaseInsensitive))
        {
            reply(501, QStringLiteral("chunked bodies are not supported"));

            return;
        }

        bool ok = true;
        const qint64 length = request.headers.contains(QStringLiteral("content-length")) ? request.headers.value(QStringLiteral("content-length")).toLongLong(&ok) : 0;

        if (!ok || length < 0)
        {
            reply(400, QStringLiteral("bad content-length"));

            return;
        }

        if (length > MaxBodyBytes)
        {
            reply(413, QStringLiteral("body too large"));

            return;
        }

        if (request.headers.value(QStringLiteral("expect")).compare(QStringLiteral("100-continue"), Qt::CaseInsensitive) == 0 && buffer_.size() < end + 4 + length)
        {
            socket_->write("HTTP/1.1 100 Continue\r\n\r\n");
            request.headers.remove(QStringLiteral("expect"));
        }

        if (buffer_.size() < end + 4 + length)
            return;

        request.body = buffer_.mid(end + 4, length);
        buffer_.remove(0, end + 4 + length);

        const QUrl url = QUrl::fromEncoded(start[1], QUrl::TolerantMode);

        request.path = url.path(QUrl::FullyDecoded);
        request.query = QUrlQuery(url.query(QUrl::FullyEncoded));

        if (request.path.isEmpty())
            request.path = QStringLiteral("/");

        closeAfter_ = request.headers.value(QStringLiteral("connection")).compare(QStringLiteral("close"), Qt::CaseInsensitive) == 0 || start[2] == "HTTP/1.0";
        busy_ = true;
        handler_(request, HttpResponder(this));
    }
}

void HttpConnection::reply(int status, const QString &message)
{
    closeAfter_ = true;
    busy_ = true;
    send(HttpResponse::error(status, message));
}

void HttpConnection::onReadyRead()
{
    if (socket_ == nullptr)
        return;

    buffer_.append(socket_->readAll());
    idle_.start();

    if (!busy_)
        parse();
}
