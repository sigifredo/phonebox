

// own
#include <PairingApi.hpp>
#include <PairingCodes.hpp>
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
        QVERIFY(started.value("appQr").toString().startsWith("<svg"));
        QVERIFY(started.value("app").toString().endsWith("/v0.11.0/PhoneBox-0.11.0.apk"));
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

    void linkLivesInTheFragment()
    {
        const QString link = PairingCodes::link("mi pc", "abcd1234ffff", 8766, {"192.168.1.20", "100.64.0.5"}, "CODE-x_y");

        QVERIFY(link.startsWith(QStringLiteral("https://ersinkoc.github.io/phonebox/pair/#v=1&")));
        QVERIFY(link.contains(QStringLiteral("pc=mi%20pc")));
        QVERIFY(link.contains(QStringLiteral("&fp=abcd1234ffff&port=8766&h=192.168.1.20,100.64.0.5&c=CODE-x_y")));
        QVERIFY(!link.left(link.indexOf('#')).contains(QStringLiteral("CODE")));
        QCOMPARE(PairingCodes::check("abcd1234ffff"), QStringLiteral("ABCD 1234"));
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

    void tenWrongGuessesDropTheCode()
    {
        PairingCodes codes;
        const auto started = codes.start(0);

        for (int i = 0; i < PairingCodes::MaxFailures; ++i)
            QVERIFY(!codes.claim(QStringLiteral("mal%1").arg(i), 1));

        QVERIFY(!codes.claim(started.code, 1));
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
