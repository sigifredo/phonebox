

// own
#include <HttpConnection.hpp>

// qt
#include <algorithm>
#include <QCryptographicHash>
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

void HttpResponder::upgradeWebSocket(const QString &key, std::function<void(const QString &)> onText)
{
    if (connection_)
        connection_->upgradeWebSocket(key, std::move(onText));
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

    // Sin caché salvo que la ruta diga otra cosa (las fotos se guardan un día).
    const bool ownCache = std::any_of(response.headers.begin(), response.headers.end(), [](const auto &header) { return header.first.compare(QStringLiteral("Cache-Control"), Qt::CaseInsensitive) == 0; });

    if (!ownCache)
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

void HttpConnection::upgradeWebSocket(const QString &key, std::function<void(const QString &)> onText)
{
    if (socket_ == nullptr || !busy_ || stream_)
        return;

    const QByteArray accept = QCryptographicHash::hash(key.toLatin1() + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1).toBase64();

    stream_ = true;
    text_ = std::move(onText);
    idle_.stop();
    socket_->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + accept + "\r\n\r\n");
    socket_->flush();

    // Lo que el cliente mandó pegado al saludo.
    QMetaObject::invokeMethod(this, &HttpConnection::parseFrames, Qt::QueuedConnection);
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

void HttpConnection::parseFrames()
{
    // Un mensaje de WebSocket (RFC 6455): los del cliente siempre van enmascarados. Solo se entienden texto, ping y cierre; un mensaje de más de 64 KB cierra.
    while (socket_ != nullptr && text_ && buffer_.size() >= 2)
    {
        const auto byte = [this](qsizetype i) { return static_cast<quint8>(buffer_[i]); };
        const int opcode = byte(0) & 0x0f;
        const bool masked = (byte(1) & 0x80) != 0;
        quint64 length = byte(1) & 0x7f;
        qsizetype at = 2;

        if (length == 126)
        {
            if (buffer_.size() < 4)
                return;

            length = (static_cast<quint64>(byte(2)) << 8) | byte(3);
            at = 4;
        }
        else if (length == 127)
        {
            close();

            return;
        }

        if (!masked || length > 65536)
        {
            close();

            return;
        }

        if (buffer_.size() < at + 4 + static_cast<qsizetype>(length))
            return;

        QByteArray payload = buffer_.mid(at + 4, static_cast<qsizetype>(length));

        for (qsizetype i = 0; i < payload.size(); ++i)
            payload[i] = static_cast<char>(payload[i] ^ buffer_[at + (i % 4)]);

        buffer_.remove(0, at + 4 + static_cast<qsizetype>(length));

        if (opcode == 0x8)
        {
            socket_->write(QByteArray("\x88\x00", 2));
            socket_->flush();
            close();

            return;
        }

        if (opcode == 0x9)
        {
            socket_->write(QByteArray(1, static_cast<char>(0x8a)) + QByteArray(1, static_cast<char>(payload.size())) + payload.left(125));
            socket_->flush();
        }
        else if (opcode == 0x1)
        {
            text_(QString::fromUtf8(payload));
        }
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

    if (text_)
    {
        parseFrames();

        return;
    }

    idle_.start();

    if (!busy_)
        parse();
}
