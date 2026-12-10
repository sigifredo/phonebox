

// own
#include <HttpServer.hpp>
#include <TlsIdentity.hpp>

// qt
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QSslSocket>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxHttp : public QObject
{
    Q_OBJECT

private:
    static HttpConnection::Handler echo()
    {
        return [](const HttpRequest &request, HttpResponder responder)
        {
            QJsonObject answer;

            answer["method"] = request.method;
            answer["path"] = request.path;
            answer["q"] = request.queryValue(QStringLiteral("q"));
            answer["body"] = QString::fromUtf8(request.body);
            answer["tls"] = request.isTls;
            responder.send(HttpResponse::json(answer));
        };
    }

    /// @brief Manda @p request por un socket ya conectado y devuelve lo que contesta el servidor.
    static QByteArray exchange(QSslSocket &socket, const QByteArray &request)
    {
        socket.write(request);

        QByteArray answer;
        QElapsedTimer timer;

        timer.start();

        // El servidor vive en este mismo hilo: se espera dejando correr el bucle de eventos.
        while ((!answer.contains("\r\n\r\n") || !(answer.endsWith("}") || answer.endsWith("\r\n\r\n"))) && timer.elapsed() < 3000)
        {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            answer += socket.readAll();
        }

        return answer;
    }

private slots:
    void plainRequestWithQueryAndBody()
    {
        HttpServer server(echo());

        QVERIFY(server.listen(QHostAddress::LocalHost, 0));

        QSslSocket socket;

        socket.connectToHost(QHostAddress::LocalHost, server.port());
        QTRY_COMPARE(socket.state(), QAbstractSocket::ConnectedState);

        const QByteArray answer = exchange(socket, "POST /api/x?q=a+b%21 HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 3\r\n\r\nabc");

        QVERIFY(answer.startsWith("HTTP/1.1 200 OK"));
        QVERIFY(answer.contains("\"q\":\"a b!\""));
        QVERIFY(answer.contains("\"body\":\"abc\""));
        QVERIFY(answer.contains("\"tls\":false"));
    }

    void keepAliveServesTwoRequests()
    {
        HttpServer server(echo());

        QVERIFY(server.listen(QHostAddress::LocalHost, 0));

        QSslSocket socket;

        socket.connectToHost(QHostAddress::LocalHost, server.port());
        QTRY_COMPARE(socket.state(), QAbstractSocket::ConnectedState);
        QVERIFY(exchange(socket, "GET /one HTTP/1.1\r\nHost: x\r\n\r\n").contains("/one"));
        QVERIFY(exchange(socket, "GET /two HTTP/1.1\r\nHost: x\r\n\r\n").contains("/two"));
    }

    void chunkedBodiesAreRefused()
    {
        HttpServer server(echo());

        QVERIFY(server.listen(QHostAddress::LocalHost, 0));

        QSslSocket socket;

        socket.connectToHost(QHostAddress::LocalHost, server.port());
        QTRY_COMPARE(socket.state(), QAbstractSocket::ConnectedState);
        QVERIFY(exchange(socket, "POST /x HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n").startsWith("HTTP/1.1 501"));
    }

    void tlsRequestAndStableFingerprint()
    {
        QTemporaryDir dir;
        const TlsIdentity identity = TlsIdentity::loadOrCreate(dir.path());

        QVERIFY(identity.isValid());
        QCOMPARE(identity.fingerprint().size(), 64);
        QCOMPARE(TlsIdentity::loadOrCreate(dir.path()).fingerprint(), identity.fingerprint());

        const QSslConfiguration tls = identity.configuration();
        HttpServer server(echo());

        QVERIFY(server.listen(QHostAddress::LocalHost, 0, &tls));

        QSslSocket socket;

        socket.setPeerVerifyMode(QSslSocket::VerifyNone);
        socket.connectToHostEncrypted(QStringLiteral("127.0.0.1"), server.port());
        QTRY_VERIFY_WITH_TIMEOUT(socket.isEncrypted(), 3000);
        QCOMPARE(QString::fromLatin1(socket.peerCertificate().digest(QCryptographicHash::Sha256).toHex()), identity.fingerprint());

        const QByteArray answer = exchange(socket, "GET /api/state HTTP/1.1\r\nHost: x\r\n\r\n");

        QVERIFY(answer.startsWith("HTTP/1.1 200 OK"));
        QVERIFY(answer.contains("\"tls\":true"));
    }

    void streamKeepsWritingUntilTheClientLeaves()
    {
        HttpResponder kept;
        HttpServer server([&kept](const HttpRequest &, HttpResponder responder)
                          {
                              responder.beginStream();
                              responder.write("event: state\ndata: {}\n\n");
                              kept = responder;
                          });

        QVERIFY(server.listen(QHostAddress::LocalHost, 0));

        QSslSocket socket;

        socket.connectToHost(QHostAddress::LocalHost, server.port());
        QTRY_COMPARE(socket.state(), QAbstractSocket::ConnectedState);
        socket.write("GET /api/stream HTTP/1.1\r\nHost: x\r\n\r\n");

        QByteArray received;

        QTRY_VERIFY((received += socket.readAll()).contains("event: state"));
        QVERIFY(received.contains("text/event-stream"));

        kept.write("event: event\ndata: 1\n\n");
        QTRY_VERIFY((received += socket.readAll()).contains("event: event"));

        socket.disconnectFromHost();
        QTRY_VERIFY(!kept.isOpen());
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxHttp)

#include "tst_phonebox_http.moc"
