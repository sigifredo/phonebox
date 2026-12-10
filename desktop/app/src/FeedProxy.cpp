

// own
#include <FeedProxy.hpp>

// qt
#include <QHostInfo>
#include <QNetworkProxy>
#include <QPair>
#include <QSet>

namespace
{
    const QSet<QString> &allowedHosts()
    {
        static const QSet<QString> hosts{
            QStringLiteral("api.open-meteo.com"),
            QStringLiteral("air-quality-api.open-meteo.com"),
            QStringLiteral("hacker-news.firebaseio.com"),
            QStringLiteral("api.frankfurter.dev"),
            QStringLiteral("api.coingecko.com"),
        };

        return hosts;
    }

    /// @brief Decodifica un cuerpo `Transfer-Encoding: chunked`. Vacío si está mal formado.
    bool unchunk(const QByteArray &raw, QByteArray &out)
    {
        qsizetype pos = 0;

        while (true)
        {
            const qsizetype eol = raw.indexOf("\r\n", pos);

            if (eol < 0)
                return false;

            bool ok = false;
            const qsizetype size = raw.mid(pos, eol - pos).split(';').first().trimmed().toLongLong(&ok, 16);

            if (!ok || size < 0)
                return false;

            pos = eol + 2;

            if (size == 0)
                return true;

            if (pos + size > raw.size())
                return false;

            out.append(raw.mid(pos, size));
            pos += size + 2;
        }
    }

    HttpResponse badGateway() { return HttpResponse::empty(502); }

    QString userAgent() { return QStringLiteral("PhoneBox/%1 (+https://github.com/ersinkoc/phonebox)").arg(QStringLiteral(PHONEBOX_VERSION)); }
} // namespace

void FeedProxy::fetch(const QString &rawUrl, Done done, QObject *parent)
{
    QUrl target;

    if (!validateTarget(rawUrl, target))
    {
        done(HttpResponse::error(400, QStringLiteral("Disallowed or invalid feed URL")));

        return;
    }

    auto *job = new FeedProxy(target, std::move(done), parent);

    job->timeout_.start(10000);

    QHostInfo::lookupHost(target.host(), job, [job](const QHostInfo &info) { job->onLookup(info.addresses()); });
}

bool FeedProxy::isPublicAddress(const QHostAddress &input)
{
    QHostAddress address = input;

    // ::ffff:a.b.c.d vale como a.b.c.d.
    if (address.protocol() == QAbstractSocket::IPv6Protocol)
    {
        bool isV4 = false;
        const quint32 v4 = address.toIPv4Address(&isV4);

        if (isV4)
            address = QHostAddress(v4);
    }

    if (address.isNull() || address.isLoopback() || address.isMulticast())
        return false;

    if (address.protocol() == QAbstractSocket::IPv4Protocol)
    {
        const quint32 ip = address.toIPv4Address();
        const int a = (ip >> 24) & 0xFF;
        const int b = (ip >> 16) & 0xFF;
        const int c = (ip >> 8) & 0xFF;

        if (a == 0 || a == 10 || a == 127 || a >= 224)
            return false;

        if (a == 100 && (b & 0xC0) == 64) // 100.64.0.0/10, CGNAT
            return false;

        if (a == 169 && b == 254) // enlace local
            return false;

        if (a == 172 && b >= 16 && b <= 31)
            return false;

        if (a == 192 && b == 168)
            return false;

        if (a == 192 && b == 0 && (c == 0 || c == 2)) // IETF y TEST-NET-1
            return false;

        if (a == 198 && (b == 18 || b == 19 || (b == 51 && c == 100))) // pruebas de rendimiento y TEST-NET-2
            return false;

        if (a == 203 && b == 0 && c == 113) // TEST-NET-3
            return false;

        return true;
    }

    if (address.protocol() == QAbstractSocket::IPv6Protocol)
    {
        const Q_IPV6ADDR v6 = address.toIPv6Address();
        const quint8 *b = v6.c;

        // Solo unicast global, 2000::/3: deja fuera ::/8, NAT64, 100::/64 y fc00::/7.
        if ((b[0] & 0xE0) != 0x20)
            return false;

        if (b[0] == 0x20 && b[1] == 0x01)
        {
            if (b[2] == 0x00 && b[3] == 0x00) // Teredo
                return false;

            if (b[2] == 0x00 && b[3] == 0x02 && b[4] == 0x00 && b[5] == 0x00) // pruebas
                return false;

            if (b[2] == 0x0D && b[3] == 0xB8) // documentación
                return false;
        }

        if (b[0] == 0x3F && b[1] == 0xFF && (b[2] & 0xF0) == 0) // documentación (RFC 9637)
            return false;

        // 6to4 debe envolver una IPv4 pública.
        if (b[0] == 0x20 && b[1] == 0x02)
            return isPublicAddress(QHostAddress((quint32(b[2]) << 24) | (quint32(b[3]) << 16) | (quint32(b[4]) << 8) | quint32(b[5])));

        return true;
    }

    return false;
}

bool FeedProxy::validateTarget(const QString &rawUrl, QUrl &target)
{
    if (rawUrl.trimmed().isEmpty() || rawUrl.size() > 2048)
        return false;

    const QUrl url(rawUrl, QUrl::StrictMode);

    if (!url.isValid() || url.scheme().toLower() != QLatin1String("https"))
        return false;

    if (url.port() != -1 || !url.userInfo().isEmpty() || !allowedHosts().contains(url.host().toLower()))
        return false;

    target = url;
    target.setHost(url.host().toLower());

    return true;
}

FeedProxy::FeedProxy(const QUrl &target, Done done, QObject *parent)
    : QObject(parent)
    , done_(std::move(done))
    , socket_(this)
    , target_(target)
    , timeout_(this)
{
    // Sin proxy del sistema: la dirección ya validada es a la que se conecta de verdad.
    socket_.setProxy(QNetworkProxy::NoProxy);
    timeout_.setSingleShot(true);

    connect(&socket_, &QSslSocket::encrypted, this, &FeedProxy::onConnected);
    connect(&socket_, &QSslSocket::readyRead, this, [this]
            {
                buffer_.append(socket_.readAll());

                // Se corta al pasar el límite sin esperar a que el servidor termine.
                if (buffer_.size() > MaxResponseBytes + 16 * 1024)
                    finish(badGateway());
            });
    connect(&socket_, &QSslSocket::disconnected, this, &FeedProxy::onDone);
    connect(&socket_, &QAbstractSocket::errorOccurred, this, [this]
            {
                // Con otra dirección por probar, se sigue con ella; si no, falló.
                if (socket_.state() != QAbstractSocket::ConnectedState && !candidates_.isEmpty())
                    connectTo(candidates_);
                else if (!buffer_.isEmpty() && socket_.state() == QAbstractSocket::ConnectedState)
                    return;
                else if (socket_.state() != QAbstractSocket::ConnectedState && buffer_.isEmpty())
                    finish(badGateway());
            });
    connect(&socket_, QOverload<const QList<QSslError> &>::of(&QSslSocket::sslErrors), this, [this] { finish(badGateway()); });
    connect(&timeout_, &QTimer::timeout, this, [this] { finish(HttpResponse::empty(504)); });
}

void FeedProxy::connectTo(const QList<QHostAddress> &addresses)
{
    candidates_ = addresses;

    if (candidates_.isEmpty())
    {
        finish(badGateway());

        return;
    }

    const QHostAddress next = candidates_.takeFirst();

    socket_.abort();
    buffer_.clear();
    // Se conecta a la dirección validada y el certificado se comprueba contra el nombre del host.
    socket_.connectToHostEncrypted(next.toString(), 443, target_.host());
}

void FeedProxy::finish(const HttpResponse &response)
{
    if (!done_)
        return;

    timeout_.stop();
    socket_.abort();

    const Done done = std::move(done_);

    done_ = nullptr;
    done(response);
    deleteLater();
}

HttpResponse FeedProxy::parse() const
{
    const qsizetype split = buffer_.indexOf("\r\n\r\n");

    if (split < 0)
        return badGateway();

    const QList<QByteArray> lines = buffer_.left(split).split('\n');
    const QList<QByteArray> status = lines.first().trimmed().split(' ');
    bool ok = false;
    const int code = status.size() >= 2 ? status[1].toInt(&ok) : 0;

    if (!ok)
        return badGateway();

    // Una redirección no se sigue: podría llevar a un host que no está permitido.
    if (code >= 300 && code < 400)
        return badGateway();

    QString contentType = QStringLiteral("application/json; charset=utf-8");
    bool chunked = false;

    for (qsizetype i = 1; i < lines.size(); ++i)
    {
        const qsizetype colon = lines[i].indexOf(':');

        if (colon < 0)
            continue;

        const QByteArray name = lines[i].left(colon).trimmed().toLower();
        const QByteArray value = lines[i].mid(colon + 1).trimmed();

        if (name == "content-type")
            contentType = QString::fromLatin1(value);
        else if (name == "transfer-encoding" && value.toLower().contains("chunked"))
            chunked = true;
        else if (name == "content-encoding" && value.toLower() != "identity")
            return badGateway();
    }

    QByteArray body = buffer_.mid(split + 4);

    if (chunked)
    {
        QByteArray plain;

        if (!unchunk(body, plain))
            return badGateway();

        body = plain;
    }

    if (body.size() > MaxResponseBytes)
        return badGateway();

    return HttpResponse::bytes(body, contentType, code);
}

void FeedProxy::onConnected()
{
    const QString path = target_.path(QUrl::FullyEncoded).isEmpty() ? QStringLiteral("/") : target_.path(QUrl::FullyEncoded);
    const QString query = target_.hasQuery() ? QStringLiteral("?") + target_.query(QUrl::FullyEncoded) : QString();

    // CoinGecko responde 403 a una petición sin User-Agent. Sin compresión: el cuerpo se entrega tal cual.
    socket_.write(QStringLiteral("GET %1%2 HTTP/1.1\r\nHost: %3\r\nUser-Agent: %4\r\nAccept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n")
                      .arg(path, query, target_.host(), userAgent())
                      .toUtf8());
}

void FeedProxy::onDone() { finish(parse()); }

void FeedProxy::onLookup(const QList<QHostAddress> &addresses)
{
    QList<QHostAddress> publicOnes;

    for (const QHostAddress &address : addresses)
        if (isPublicAddress(address))
            publicOnes.append(address);

    // Primero IPv4: un equipo sin IPv6 no pierde tiempo.
    std::stable_sort(publicOnes.begin(), publicOnes.end(), [](const QHostAddress &a, const QHostAddress &b) { return a.protocol() == QAbstractSocket::IPv4Protocol && b.protocol() != QAbstractSocket::IPv4Protocol; });
    connectTo(publicOnes);
}
