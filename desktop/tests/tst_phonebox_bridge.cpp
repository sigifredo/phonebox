

// own
#include <BridgeApi.hpp>
#include <BridgeStream.hpp>
#include <ClipboardBridge.hpp>
#include <ConfigStore.hpp>
#include <NotificationBridge.hpp>
#include <OneTimeCode.hpp>

// qt
#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxBridge : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir dir_;

    QString configWith(const QJsonObject &bridge)
    {
        const QString path = dir_.path() + QStringLiteral("/config-%1.json").arg(QString::number(qHash(QJsonDocument(bridge).toJson())));
        QFile file(path);

        file.open(QIODevice::WriteOnly);
        file.write(QJsonDocument(QJsonObject{{"bridge", bridge}}).toJson());

        return path;
    }

    static HttpRequest post(const QString &path, const QJsonObject &body, const QString &device = QStringLiteral("phone1"))
    {
        HttpRequest request;

        request.method = QStringLiteral("POST");
        request.path = path;
        request.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
        request.headers.insert(QStringLiteral("x-phonebox-device"), device);

        return request;
    }

private slots:
    void apiRefusesBeforeReadingAndMapsResults()
    {
        BridgeStream stream;
        bool clipboardOn = false;
        ClipboardBridge clipboard(stream, [&clipboardOn] { return clipboardOn; });
        ConfigStore off(configWith(QJsonObject{{"clipboard", false}, {"notifications", false}}));
        ConfigStore on(configWith(QJsonObject{{"clipboard", true}, {"notifications", true}}));
        bool handled = false;

        // Apagado: 403 aunque el cuerpo ni sea JSON.
        {
            BridgeApi::Context context{clipboard, off, nullptr};
            HttpRequest request = post("/api/bridge/clipboard", {});

            request.body = "no es json";

            QCOMPARE(BridgeApi::handle(request, context, handled).status, 403);
            QVERIFY(handled);
            QCOMPARE(BridgeApi::handle(post("/api/bridge/notification", {}), context, handled).status, 501);
        }

        clipboardOn = true;

        {
            BridgeApi::Context context{clipboard, on, nullptr};
            HttpRequest bad = post("/api/bridge/clipboard", {});

            bad.body = "no es json";
            QCOMPARE(BridgeApi::handle(bad, context, handled).status, 400);
            QCOMPARE(BridgeApi::handle(post("/api/bridge/clipboard", QJsonObject{{"text", ""}}), context, handled).status, 400);
            QCOMPARE(BridgeApi::handle(post("/api/bridge/clipboard", QJsonObject{{"text", 5}}), context, handled).status, 400);

            HttpRequest big = post("/api/bridge/clipboard", {});

            big.body = QByteArray(BridgeApi::MaxClipboardBytes + 1, 'x');
            QCOMPARE(BridgeApi::handle(big, context, handled).status, 413);
            QCOMPARE(BridgeApi::handle(post("/api/bridge/clipboard", QJsonObject{{"text", QString(ClipboardBridge::MaxBytes + 1, 'x')}}), context, handled).status, 413);
            QCOMPARE(BridgeApi::handle(post("/api/bridge/clipboard", QJsonObject{{"text", "hola"}}), context, handled).status, 200);
            QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("hola"));
        }

        // Notificaciones con puente y encendido.
        QList<NotificationBridge::Post> shown;
        NotificationBridge bridge(&clipboard, [] { return QPair<bool, bool>(true, false); }, [&shown](const NotificationBridge::Post &post) { shown.append(post); });
        BridgeApi::Context context{clipboard, on, &bridge};

        QCOMPARE(BridgeApi::handle(post("/api/bridge/notification", QJsonObject{{"key", "k"}}), context, handled).status, 400);
        QCOMPARE(BridgeApi::handle(post("/api/bridge/notification", QJsonObject{{"title", "t"}}), context, handled).status, 400);
        QCOMPARE(BridgeApi::handle(post("/api/bridge/notification", QJsonObject{{"key", "k"}, {"title", "t"}}), context, handled).status, 200);
        QCOMPARE(BridgeApi::handle(post("/api/bridge/notification", QJsonObject{{"key", "k"}, {"title", "t"}}), context, handled).status, 200);
        QCOMPARE(BridgeApi::handle(post("/api/bridge/notification/test", {}), context, handled).status, 200);

        // Una ruta ajena no se toca.
        HttpRequest other;

        other.method = "GET";
        other.path = "/api/otra";
        BridgeApi::handle(other, context, handled);
        QVERIFY(!handled);
    }

    void codesAreFoundOnlyWhenSure()
    {
        QFETCH(QString, text);
        QFETCH(QString, code);

        QCOMPARE(OneTimeCode::find(text), code);
    }

    void codesAreFoundOnlyWhenSure_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("code");

        QTest::newRow("english") << "Your verification code is 482913" << "482913";
        QTest::newRow("code first") << "482913 is your Google verification code" << "482913";
        QTest::newRow("greek") << "Ο κωδικός σας είναι 482913" << "482913";
        QTest::newRow("greek caps") << "ΚΩΔΙΚΟΣ 482913" << "482913";
        QTest::newRow("dash") << "Κωδικός: 482-913" << "482913";
        QTest::newRow("space") << "Your code is 4829 13" << "482913";
        QTest::newRow("short") << "Your OTP: 7391" << "7391";
        QTest::newRow("same twice") << "Code 482913. Again: your code 482913" << "482913";
        QTest::newRow("sentence end") << "Your code is 482913." << "482913";
        QTest::newRow("year not a code") << "Your code is 482913, sent on 24 Nov 2026" << "482913";
        QTest::newRow("order excluded") << "Order 483920 shipped. Code: 123456" << "123456";
        QTest::newRow("two codes") << "Your PIN is 1234 and code 5678" << "";
        QTest::newRow("no keyword") << "Your balance is 123456 EUR" << "";
        QTest::newRow("phone number") << "Call 210-555-1234 about your code" << "";
        QTest::newRow("date") << "Your code review is on 2026-11-23" << "";
        QTest::newRow("glued") << "code A1234B" << "";
        QTest::newRow("too short") << "code 123" << "";
        QTest::newRow("too long") << "code 123456789" << "";
        QTest::newRow("no digits") << "Your code is ready" << "";
        QTest::newRow("pin inside a word") << "pinterest board 4829" << "";
        QTest::newRow("other line") << "Your code is soon.\n\n482913 other text" << "";
        QTest::newRow("card end") << "Your card ending 4321 was charged. Not you? Verify now" << "";
        QTest::newRow("amount") << "Verify: you paid $1500 today" << "";
        QTest::newRow("amount spaced") << "Verify: you paid $ 1500 today" << "";
        QTest::newRow("zip") << "Zip code 10557 is not served" << "";
        QTest::newRow("reference") << "Code valid for 10 minutes. Ref 123456" << "";
        QTest::newRow("rupees") << "Rs.1500 debited, OTP requested" << "";
        QTest::newRow("date words") << "Your verification code expired on Nov 24th, 2026." << "";
        QTest::newRow("cut text") << "Your verification code is 1234…" << "";
        QTest::newRow("arabic digits") << "code ١٢٣٤٥٦" << "";
        QTest::newRow("empty") << "" << "";
    }

    void deviceIdsAreStrict()
    {
        QCOMPARE(BridgeApi::deviceId("abc123"), QStringLiteral("abc123"));
        QVERIFY(BridgeApi::deviceId("").isEmpty());
        QVERIFY(BridgeApi::deviceId("a b").isEmpty());
        QVERIFY(BridgeApi::deviceId("a-b").isEmpty());
        QVERIFY(BridgeApi::deviceId(QString(33, 'a')).isEmpty());
        QVERIFY(BridgeApi::deviceId("ñandú").isEmpty());
    }

    void frameKeepsNewlinesInsideTheJsonString()
    {
        const QByteArray frame = BridgeStream::frame(BridgeStream::Event{0, "clipboard", QString(), 7, "línea 1\nlínea 2\n\n"});

        QVERIFY(frame.startsWith("id: 7\nevent: clipboard\ndata: "));
        QVERIFY(frame.endsWith("\n\n"));
        // Dentro del dato no hay saltos de línea reales: el texto no puede terminar el cuadro.
        QCOMPARE(frame.mid(frame.indexOf("data: ")).count('\n'), 2);
    }

    void lastEventIdIsStrict()
    {
        QCOMPARE(BridgeStream::lastEventId({"12"}), std::optional<qint64>(12));
        QVERIFY(!BridgeStream::lastEventId({}));
        QVERIFY(!BridgeStream::lastEventId({"1", "2"}));
        QVERIFY(!BridgeStream::lastEventId({"-1"}));
        QVERIFY(!BridgeStream::lastEventId({"+1"}));
        QVERIFY(!BridgeStream::lastEventId({"1 "}));
        QVERIFY(!BridgeStream::lastEventId({"abc"}));
        QVERIFY(!BridgeStream::lastEventId({"99999999999999999999"}));
    }

    void notificationsAreDedupedBurstLimitedAndCodesCopied()
    {
        qint64 now = 5000000;
        bool on = true;
        bool codes = true;
        QList<NotificationBridge::Post> shown;
        BridgeStream stream;
        ClipboardBridge clipboard(stream, [] { return false; });
        NotificationBridge bridge(&clipboard, [&] { return QPair<bool, bool>(on, codes); }, [&shown](const NotificationBridge::Post &post) { shown.append(post); }, [&now] { return now; });
        NotificationBridge::Phone phone;

        phone.app = "Mensajes";
        phone.category = "message";
        phone.key = "k1";
        phone.title = "Banco";
        phone.text = "Your verification code is 482913";

        QCOMPARE(bridge.receive(phone, "phone1"), NotificationBridge::Result::Queued);
        QCOMPARE(bridge.receive(phone, "phone1"), NotificationBridge::Result::Duplicate);
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("482913"));

        bridge.drain();
        QCOMPARE(shown.size(), 1);
        QCOMPARE(shown[0].title, QStringLiteral("Banco"));
        QVERIFY(shown[0].subtitle.contains("Code copied"));
        QVERIFY(shown[0].subtitle.contains("Mensajes"));

        // Una app que manda 15 avisos seguidos: salen 10 y el resto se resume al acabar la ventana.
        shown.clear();

        for (int i = 0; i < 15; ++i)
        {
            NotificationBridge::Phone burst;

            burst.app = "Chat";
            burst.category = "message";
            burst.key = QStringLiteral("b%1").arg(i);
            burst.title = QStringLiteral("t%1").arg(i);
            burst.text = QStringLiteral("x%1").arg(i);
            bridge.receive(burst, "phone1");
        }

        bridge.drain();
        QCOMPARE(shown.size(), 10);

        now += NotificationBridge::BurstWindowMs + 1;
        bridge.drain();
        QCOMPARE(shown.size(), 11);
        QCOMPARE(shown.last().title, QStringLiteral("5 more from Chat"));

        // Una llamada: sin copiar códigos y con su propio texto.
        shown.clear();
        NotificationBridge::Phone call;

        call.app = "Teléfono";
        call.category = "call";
        call.key = "c1";
        call.title = "Mamá";
        call.text = "code 111111";
        QGuiApplication::clipboard()->setText("antes");
        bridge.receive(call, "phone1");
        bridge.drain();
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("antes"));
        QVERIFY(shown.last().subtitle.contains("Incoming call"));

        // Apagado: se rechaza y lo encolado se descarta.
        NotificationBridge::Phone later;

        later.app = "App";
        later.category = "message";
        later.key = "z";
        later.title = "tarde";
        QCOMPARE(bridge.receive(later, "phone1"), NotificationBridge::Result::Queued);
        on = false;
        shown.clear();
        bridge.drain();
        QVERIFY(shown.isEmpty());
        QCOMPARE(bridge.receive(later, "phone1"), NotificationBridge::Result::Off);
    }

    void phoneTextReachesTheClipboardAndOtherPhonesButNotItself()
    {
        bool on = true;
        BridgeStream stream;
        ClipboardBridge bridge(stream, [&on] { return on; });

        QCOMPARE(bridge.receiveFromPhone("desde el móvil", "phone1"), ClipboardBridge::Result::Stored);
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("desde el móvil"));
        QCOMPARE(stream.since(0, "phone2").size(), 1);
        QCOMPARE(stream.since(0, "phone1").size(), 0);

        // El eco de lo que acabamos de escribir no se vuelve a publicar.
        QTest::qWait(400);
        QCOMPARE(stream.seq(), 1);

        QCOMPARE(bridge.receiveFromPhone(QString(ClipboardBridge::MaxBytes + 1, 'x'), "phone1"), ClipboardBridge::Result::TooLarge);

        on = false;
        QCOMPARE(bridge.receiveFromPhone("apagado", "phone1"), ClipboardBridge::Result::Off);
    }

    void streamKeepsTheLast20AndClears()
    {
        BridgeStream stream;

        for (int i = 0; i < 30; ++i)
            stream.publish("clipboard", QString::number(i), QString());

        QCOMPARE(stream.since(0, QString()).size(), BridgeStream::MaxEvents);
        QCOMPARE(stream.seq(), 30);

        stream.clear();
        QVERIFY(stream.since(0, QString()).isEmpty());
        // La numeración sigue.
        QCOMPARE(stream.publish("clipboard", "x", QString()).seq, 31);
    }

    void streamReplaysOnlyRecentEventsOfOthers()
    {
        qint64 now = 1000000;
        BridgeStream stream([&now] { return now; });

        stream.publish("clipboard", "a", "phone1");
        stream.publish("clipboard", "b", "phone2");
        stream.publish("clipboard", "c", QString());

        QCOMPARE(stream.seq(), 3);

        // Sin id: solo lo que pase desde ahora.
        QVERIFY(stream.resume(std::nullopt, "phone1").replay.isEmpty());
        QCOMPARE(stream.resume(std::nullopt, "phone1").start, 3);

        // Con id: lo posterior, sin lo que mandó el propio teléfono.
        QCOMPARE(stream.resume(0, "phone1").replay.size(), 2);
        QCOMPARE(stream.since(0, "phone2").size(), 2);
        QCOMPARE(stream.since(2, "phone1").size(), 1);

        // Un id mayor que el actual viene de antes de un reinicio: cuenta como ninguno.
        QVERIFY(stream.resume(99, "phone1").replay.isEmpty());

        // Pasada la ventana, nada se repite.
        now += BridgeStream::ReplayWindowMs + 1;
        QVERIFY(stream.resume(0, "phone1").replay.isEmpty());
        QVERIFY(!stream.stillQueued(1));
    }

    void whatTheUserCopiesIsPublishedWhileOnAndForgottenWhenOff()
    {
        bool on = true;
        BridgeStream stream;
        ClipboardBridge bridge(stream, [&on] { return on; });

        QGuiApplication::clipboard()->setText("copiado aquí");
        QTRY_COMPARE_WITH_TIMEOUT(stream.seq(), 1, 2000);
        QCOMPARE(stream.since(0, "phone1").first().text, QStringLiteral("copiado aquí"));
        QVERIFY(stream.since(0, "phone1").first().origin.isEmpty());

        // Un código copiado solo para el usuario no se reparte.
        QVERIFY(bridge.writeLocalOnly("123456"));
        QTest::qWait(400);
        QCOMPARE(stream.seq(), 1);

        on = false;
        QGuiApplication::clipboard()->setText("ya no");
        QTRY_VERIFY_WITH_TIMEOUT(stream.since(0, QString()).isEmpty(), 2000);
        QCOMPARE(stream.seq(), 1);
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");

    QApplication app(argc, argv);
    TstPhoneboxBridge test;

    return QTest::qExec(&test, argc, argv);
}

#include "tst_phonebox_bridge.moc"
