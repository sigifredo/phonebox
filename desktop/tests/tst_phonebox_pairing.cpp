

// own
#include <BeaconAnnouncer.hpp>
#include <PairingApi.hpp>
#include <PairingCodes.hpp>
#include <PairRequests.hpp>
#include <PhoneRegistry.hpp>

// qt
#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>
#include <QUrl>

class TstPhoneboxPairing : public QObject
{
    Q_OBJECT

private:
    static PairingApi::Context context(bool enabled = true, bool active = true)
    {
        PairingApi::Context c;

        c.active = active;
        c.fingerprint = QStringLiteral("ab12cd34") + QString(56, QLatin1Char('e'));
        c.hosts = {"192.168.1.20", "100.64.0.5"};
        c.lan = QJsonObject{{"enabled", enabled}, {"port", 8766}, {"token", "TOKEN-WIFI"}};
        c.macs = {"AA:BB:CC:DD:EE:FF"};
        c.pc = QStringLiteral("mi pc");
        c.port = 8766;
        c.usbPort = 40000;
        c.version = QStringLiteral("0.11.0");

        return c;
    }

    static QJsonObject json(const HttpResponse &response) { return QJsonDocument::fromJson(response.body).object(); }

    static HttpRequest request(const QString &method, const QString &target, const QByteArray &body = {}, int localPort = 8766)
    {
        HttpRequest r;
        const QUrl url(target);

        r.method = method;
        r.path = url.path();
        r.query = QUrlQuery(url.query());
        r.body = body;
        r.localPort = localPort;

        if (!body.isEmpty())
            r.headers.insert(QStringLiteral("content-type"), QStringLiteral("application/json"));

        return r;
    }

private slots:
    void anOldDialogCannotCancelANewerPairing()
    {
        PairingCodes codes;
        const auto first = codes.start(0);
        const auto second = codes.start(0);

        QVERIFY(!codes.claim(first.code, 1));
        codes.cancel(first.attempt);
        QVERIFY(codes.claim(second.code, 1));

        const auto third = codes.start(0);

        codes.cancel(third.attempt);
        QVERIFY(!codes.claim(third.code, 1));
    }

    void aRequestIsAcceptedAndDeliveredOnce()
    {
        PairRequests requests;
        PairingApi::Context c = context();
        PairingCodes codes;
        bool handled = false;
        QStringList seen;

        c.lan["discoverable"] = true;
        c.requests = &requests;
        connect(&requests, &PairRequests::requested, this, [&seen](const QString &id) { seen.append(id); });

        const QByteArray nonce = QByteArray(32, 'a');
        const QJsonObject began = json(PairingApi::handle(request("POST", "/api/pair/request", "{\"name\":\"Pixel\",\"nonce\":\"" + nonce + "\"}"), c, codes, handled));
        const QString id = began.value("id").toString();

        QVERIFY(!id.isEmpty());
        QCOMPARE(seen, QStringList{id});
        QCOMPARE(began.value("nonce").toString().size(), 32);

        // El teléfono calcula el mismo número que el PC con la huella que vio.
        PairRequests::Pending pending;

        QVERIFY(requests.current(QDateTime::currentMSecsSinceEpoch(), pending));
        QCOMPARE(pending.code, PairRequests::code(c.fingerprint, nonce, began.value("nonce").toString()));
        QCOMPARE(pending.name, QStringLiteral("Pixel"));

        const QByteArray poll = "{\"id\":\"" + id.toUtf8() + "\",\"nonce\":\"" + nonce + "\"}";

        QCOMPARE(json(PairingApi::handle(request("POST", "/api/pair/poll", poll), c, codes, handled)).value("state").toString(), QStringLiteral("pending"));
        QVERIFY(requests.accept(id, QDateTime::currentMSecsSinceEpoch()));

        const QJsonObject accepted = json(PairingApi::handle(request("POST", "/api/pair/poll", poll), c, codes, handled));

        QCOMPARE(accepted.value("state").toString(), QStringLiteral("accepted"));
        QCOMPARE(accepted.value("token").toString(), QStringLiteral("TOKEN-WIFI"));
        QCOMPARE(accepted.value("fingerprint").toString(), c.fingerprint);
        // Se entrega una sola vez.
        QCOMPARE(PairingApi::handle(request("POST", "/api/pair/poll", poll), c, codes, handled).status, 403);
    }

    void aRequestNeedsTheSwitchAndAValidBody()
    {
        PairRequests requests;
        PairingApi::Context c = context();
        PairingCodes codes;
        bool handled = false;
        const QByteArray good = "{\"name\":\"Pixel\",\"nonce\":\"" + QByteArray(32, 'b') + "\"}";

        c.requests = &requests;
        QCOMPARE(PairingApi::handle(request("POST", "/api/pair/request", good), c, codes, handled).status, 403);

        c.lan["discoverable"] = true;
        QCOMPARE(PairingApi::handle(request("POST", "/api/pair/request", "{\"name\":\"x\",\"nonce\":\"corto\"}"), c, codes, handled).status, 400);
        QCOMPARE(PairingApi::handle(request("POST", "/api/pair/request", "{\"name\":\"\",\"nonce\":\"" + QByteArray(32, 'b') + "\"}"), c, codes, handled).status, 400);
        QCOMPARE(PairingApi::handle(request("POST", "/api/pair/request", good), c, codes, handled).status, 200);
        // Con una viva y sin resolver, otra no entra.
        QCOMPARE(PairingApi::handle(request("POST", "/api/pair/request", good), c, codes, handled).status, 409);

        // Sin el Wi-Fi activo, tampoco.
        PairingApi::Context off = context(true, false);

        off.lan["discoverable"] = true;
        off.requests = &requests;
        QCOMPARE(PairingApi::handle(request("POST", "/api/pair/request", good), off, codes, handled).status, 403);
    }

    void aWrongNonceLearnsNothing()
    {
        PairRequests requests;
        PairRequests::Pending pending;
        int status = 0;
        const QString fp(64, QLatin1Char('c'));
        const QString nonce(32, QLatin1Char('d'));

        QVERIFY(requests.begin("Pixel", nonce, fp, 1000, pending, status));
        QCOMPARE(requests.poll(pending.id, QString(32, QLatin1Char('e')), 1001), PairRequests::State::Unknown);
        QCOMPARE(requests.poll("nope", nonce, 1001), PairRequests::State::Unknown);
        QCOMPARE(requests.poll(pending.id, nonce, 1001), PairRequests::State::Pending);
        QVERIFY(requests.reject(pending.id));
        QCOMPARE(requests.poll(pending.id, nonce, 1002), PairRequests::State::Rejected);
        QCOMPARE(requests.poll(pending.id, nonce, 1003), PairRequests::State::Unknown);
    }

    void cancelNeedsAnAttempt()
    {
        PairingCodes codes;
        bool handled = false;

        QCOMPARE(PairingApi::handle(request("POST", "/api/pair/cancel"), context(), codes, handled).status, 400);
        QCOMPARE(PairingApi::handle(request("POST", "/api/pair/cancel?attempt=1"), context(), codes, handled).status, 200);
    }

    void claimBodyIsStrict()
    {
        QCOMPARE(PairingCodes::readClaimCode(request("POST", "/api/pair/claim", "{\"code\":\"abc\"}")), QStringLiteral("abc"));
        QVERIFY(PairingCodes::readClaimCode(request("POST", "/api/pair/claim", "{")).isEmpty());
        QVERIFY(PairingCodes::readClaimCode(request("POST", "/api/pair/claim", "{\"code\":5}")).isEmpty());
        QVERIFY(PairingCodes::readClaimCode(request("POST", "/api/pair/claim", "{\"code\":\"\"}")).isEmpty());
        QVERIFY(PairingCodes::readClaimCode(request("POST", "/api/pair/claim", "{\"code\":\"" + QByteArray(65, 'a') + "\"}")).isEmpty());
        QVERIFY(PairingCodes::readClaimCode(request("POST", "/api/pair/claim", QByteArray(2000, ' '))).isEmpty());

        HttpRequest plain = request("POST", "/api/pair/claim", "{\"code\":\"abc\"}");

        plain.headers.insert(QStringLiteral("content-type"), QStringLiteral("text/plain"));
        QVERIFY(PairingCodes::readClaimCode(plain).isEmpty());
    }

    void codeExpires()
    {
        PairingCodes codes;
        const auto started = codes.start(0);

        QVERIFY(!codes.claim(started.code, PairingCodes::LifetimeMs + 1));
        QVERIFY(!codes.claim(started.code, 1));
    }

    void codeWorksOnce()
    {
        PairingCodes codes;
        const auto started = codes.start(1000);

        QVERIFY(started.code.size() >= 22);
        QCOMPARE(started.expiresAt, 1000 + PairingCodes::LifetimeMs);
        QVERIFY(!codes.claim("otro", 2000));
        QVERIFY(codes.claim(started.code, 2000));
        QVERIFY(!codes.claim(started.code, 2000));
        QCOMPARE(codes.claims(), 1);
    }

    void fullFlowOverWifi()
    {
        PairingCodes codes;
        bool handled = false;
        const QJsonObject started = json(PairingApi::handle(request("POST", "/api/pair/start"), context(), codes, handled));

        QVERIFY(handled);
        QVERIFY(started.value("enabled").toBool());
        QVERIFY(started.value("qr").toString().startsWith("<svg"));
        QVERIFY(!started.contains("app"));
        QCOMPARE(started.value("check").toString(), QStringLiteral("AB12 CD34"));

        const QString link = started.value("link").toString();
        const QString code = link.mid(link.indexOf("&c=") + 3);

        QCOMPARE(PairingApi::handle(request("POST", "/api/pair/claim", "{\"code\":\"mal\"}"), context(), codes, handled).status, 403);

        const HttpResponse claimed = PairingApi::handle(request("POST", "/api/pair/claim", "{\"code\":\"" + code.toUtf8() + "\"}"), context(), codes, handled);

        QCOMPARE(claimed.status, 200);
        QCOMPARE(json(claimed).value("token").toString(), QStringLiteral("TOKEN-WIFI"));
        QCOMPARE(json(claimed).value("port").toInt(), 8766);
        QCOMPARE(json(claimed).value("hosts").toArray().size(), 2);
        QCOMPARE(json(claimed).value("macs").toArray().first().toString(), QStringLiteral("AA:BB:CC:DD:EE:FF"));
        QCOMPARE(PairingApi::handle(request("POST", "/api/pair/claim", "{\"code\":\"" + code.toUtf8() + "\"}"), context(), codes, handled).status, 403);
        QCOMPARE(json(PairingApi::handle(request("GET", "/api/pair/status"), context(), codes, handled)).value("claims").toInt(), 1);
    }

    void lanStatus()
    {
        PairingCodes codes;
        bool handled = false;
        QJsonObject lan = json(PairingApi::handle(request("GET", "/api/lan"), context(), codes, handled));

        QVERIFY(lan.value("active").toBool());
        QVERIFY(!lan.value("restartNeeded").toBool());
        QCOMPARE(lan.value("fingerprint").toString().left(8), QStringLiteral("ab12cd34"));

        // Se encendió en los ajustes pero el agente aún no lo abrió.
        lan = json(PairingApi::handle(request("GET", "/api/lan"), context(true, false), codes, handled));
        QVERIFY(lan.value("restartNeeded").toBool());
        QVERIFY(lan.value("fingerprint").isNull());

        PairingApi::Context problem = context(true, false);

        problem.portProblem = QStringLiteral("port 8766 could not be opened");
        lan = json(PairingApi::handle(request("GET", "/api/lan"), problem, codes, handled));
        QVERIFY(!lan.value("restartNeeded").toBool());
        QVERIFY(lan.value("portProblem").isString());
    }

    void linkOpensTheAppDirectly()
    {
        const QString link = PairingCodes::link("mi pc", "abcd1234ffff", 8766, {"192.168.1.20", "100.64.0.5"}, "CODE-x_y");

        QVERIFY(link.startsWith(QStringLiteral("phonebox://pair?v=1&")));
        QVERIFY(link.contains(QStringLiteral("pc=mi%20pc")));
        QVERIFY(link.contains(QStringLiteral("&fp=abcd1234ffff&port=8766&h=192.168.1.20,100.64.0.5&c=CODE-x_y")));
        QVERIFY(!link.contains(QStringLiteral("http")));
        QCOMPARE(PairingCodes::check("abcd1234ffff"), QStringLiteral("ABCD 1234"));
    }

    void namesAreCleanedBeforeTheyAreShown()
    {
        QCOMPARE(PairRequests::sanitizeName(QStringLiteral("Pi\u202Exel\n  de   Ana\u0007")), QStringLiteral("Pixel de Ana"));
        QCOMPARE(PairRequests::sanitizeName(QString(200, QLatin1Char('a'))).size(), PairRequests::MaxName);
        QVERIFY(PairRequests::sanitizeName(QStringLiteral("\u202E\n")).isEmpty());
    }

    void phoneRegistryOnlyKeepsRealIds()
    {
        PhoneRegistry registry;

        registry.touch("abc123", "Pixel 8", "USB");
        registry.touch("mala-id", "x", "USB");
        registry.touch(QString(33, QLatin1Char('a')), "x", "USB");
        registry.touch("sin", "", "Wi-Fi");

        QCOMPARE(registry.all().size(), 2);

        for (const PhoneRegistry::Seen &seen : registry.all())
        {
            if (seen.id == "sin")
                QCOMPARE(seen.model, QStringLiteral("Android phone"));
            else
                QCOMPARE(seen.model, QStringLiteral("Pixel 8"));
        }
    }

    void requestsExpireAndAreRateLimited()
    {
        PairRequests requests;
        PairRequests::Pending pending;
        int status = 0;
        const QString fp(64, QLatin1Char('c'));
        const QString nonce(32, QLatin1Char('d'));

        QVERIFY(requests.begin("Pixel", nonce, fp, 0, pending, status));
        QVERIFY(!requests.accept(pending.id, PairRequests::LifetimeMs + 1));
        QCOMPARE(requests.poll(pending.id, nonce, PairRequests::LifetimeMs + 1), PairRequests::State::Expired);

        // Cada solicitud nueva se rechaza al terminar la anterior, y pasado el tope por minuto se frena.
        qint64 now = PairRequests::LifetimeMs + 10;
        int made = 1;

        for (; made < PairRequests::MaxPerMinute + 3; ++made)
        {
            if (!requests.begin("Pixel", nonce, fp, now, pending, status))
                break;

            requests.reject(pending.id);
            now += 1;
        }

        QCOMPARE(status, 429);
        QVERIFY(requests.begin("Pixel", nonce, fp, now + 61000, pending, status));
    }

    void tenWrongGuessesDropTheCode()
    {
        PairingCodes codes;
        const auto started = codes.start(0);

        for (int i = 0; i < PairingCodes::MaxFailures; ++i)
            QVERIFY(!codes.claim(QStringLiteral("mal%1").arg(i), 1));

        QVERIFY(!codes.claim(started.code, 1));
    }

    void theBeaconCarriesNoKey()
    {
        const QJsonObject beacon = QJsonDocument::fromJson(BeaconAnnouncer::encode("mi pc", 8766, "abcd")).object();

        QCOMPARE(beacon.value("app").toString(), QStringLiteral("phonebox"));
        QCOMPARE(beacon.value("port").toInt(), 8766);
        QCOMPARE(beacon.value("fp").toString(), QStringLiteral("abcd"));
        QCOMPARE(beacon.keys().size(), 5);
        QVERIFY(!beacon.contains("token"));
    }

    void theCodeDependsOnTheCertificate()
    {
        const QString nonceA(32, QLatin1Char('1'));
        const QString nonceB(32, QLatin1Char('2'));
        const QString real(64, QLatin1Char('a'));
        const QString other(64, QLatin1Char('b'));

        // El vector que comparte la app Android (PairBeaconTest).
        QCOMPARE(PairRequests::code(real, nonceA, nonceB), QStringLiteral("728273"));
        QCOMPARE(PairRequests::code(real, nonceA, nonceB).size(), 6);
        QCOMPARE(PairRequests::code(real, nonceA, nonceB), PairRequests::code(real, nonceA, nonceB));
        QVERIFY(PairRequests::code(real, nonceA, nonceB) != PairRequests::code(other, nonceA, nonceB));
        QVERIFY(PairRequests::code(real, nonceA, nonceB) != PairRequests::code(real, nonceB, nonceA));
    }

    void usbPairGivesTheWifiData()
    {
        PairingCodes codes;
        bool handled = false;
        const QJsonObject over = json(PairingApi::handle(request("GET", "/api/pair", {}, 40000), context(), codes, handled));

        QVERIFY(over.value("enabled").toBool());
        QCOMPARE(over.value("token").toString(), QStringLiteral("TOKEN-WIFI"));
        QCOMPARE(over.value("fingerprint").toString().left(8), QStringLiteral("ab12cd34"));

        QVERIFY(!json(PairingApi::handle(request("GET", "/api/pair", {}, 40000), context(false, false), codes, handled)).value("enabled").toBool());

        // Por otro puerto no es de aquí.
        PairingApi::handle(request("GET", "/api/pair", {}, 8766), context(), codes, handled);
        QVERIFY(!handled);
    }

    void wifiOffRefusesEverything()
    {
        PairingCodes codes;
        bool handled = false;

        QVERIFY(!json(PairingApi::handle(request("POST", "/api/pair/start"), context(false, false), codes, handled)).value("enabled").toBool());
        QCOMPARE(PairingApi::handle(request("POST", "/api/pair/claim", "{\"code\":\"x\"}"), context(false, false), codes, handled).status, 403);
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxPairing)

#include "tst_phonebox_pairing.moc"
