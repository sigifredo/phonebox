

// own
#include <FeedProxy.hpp>

// qt
#include <QTest>

class TstPhoneboxProxy : public QObject
{
    Q_OBJECT

private slots:
    void onlyKnownHostsOverHttps()
    {
        QUrl target;

        QVERIFY(FeedProxy::validateTarget("https://api.open-meteo.com/v1/forecast?latitude=1", target));
        QCOMPARE(target.host(), QStringLiteral("api.open-meteo.com"));
        QVERIFY(FeedProxy::validateTarget("https://API.COINGECKO.COM/api/v3/ping", target));
        QVERIFY(FeedProxy::validateTarget("https://hacker-news.firebaseio.com/v0/topstories.json", target));

        QVERIFY(!FeedProxy::validateTarget("", target));
        QVERIFY(!FeedProxy::validateTarget("http://api.open-meteo.com/", target));
        QVERIFY(!FeedProxy::validateTarget("https://api.open-meteo.com:8443/", target));
        QVERIFY(!FeedProxy::validateTarget("https://user:pw@api.open-meteo.com/", target));
        QVERIFY(!FeedProxy::validateTarget("https://evil.example.com/", target));
        QVERIFY(!FeedProxy::validateTarget("https://api.open-meteo.com.evil.com/", target));
        QVERIFY(!FeedProxy::validateTarget("https://127.0.0.1/", target));
        QVERIFY(!FeedProxy::validateTarget("file:///etc/passwd", target));
        QVERIFY(!FeedProxy::validateTarget("https://api.open-meteo.com/" + QString(2100, QLatin1Char('a')), target));
    }

    void publicAddresses()
    {
        QFETCH(QString, address);
        QFETCH(bool, isPublic);

        QCOMPARE(FeedProxy::isPublicAddress(QHostAddress(address)), isPublic);
    }

    void publicAddresses_data()
    {
        QTest::addColumn<QString>("address");
        QTest::addColumn<bool>("isPublic");

        QTest::newRow("google dns") << "8.8.8.8" << true;
        QTest::newRow("cloudflare") << "1.1.1.1" << true;
        QTest::newRow("loopback") << "127.0.0.1" << false;
        QTest::newRow("this network") << "0.0.0.0" << false;
        QTest::newRow("10/8") << "10.1.2.3" << false;
        QTest::newRow("172.16/12") << "172.20.0.1" << false;
        QTest::newRow("172.32 is public") << "172.32.0.1" << true;
        QTest::newRow("192.168") << "192.168.1.5" << false;
        QTest::newRow("link local / metadata") << "169.254.169.254" << false;
        QTest::newRow("cgnat / tailscale") << "100.100.1.1" << false;
        QTest::newRow("test-net-3") << "203.0.113.9" << false;
        QTest::newRow("benchmark") << "198.19.0.1" << false;
        QTest::newRow("multicast") << "239.1.1.1" << false;
        QTest::newRow("v6 loopback") << "::1" << false;
        QTest::newRow("v6 unique local") << "fd00::1" << false;
        QTest::newRow("v6 link local") << "fe80::1" << false;
        QTest::newRow("v6 documentation") << "2001:db8::1" << false;
        QTest::newRow("v6 teredo") << "2001:0:1::1" << false;
        QTest::newRow("v6 global") << "2606:4700:4700::1111" << true;
        QTest::newRow("v4 mapped private") << "::ffff:10.0.0.1" << false;
        QTest::newRow("v4 mapped public") << "::ffff:8.8.8.8" << true;
        QTest::newRow("6to4 of private") << "2002:c0a8:0101::1" << false;
        QTest::newRow("6to4 of public") << "2002:0808:0808::1" << true;
    }

    void refusedUrlAnswers400ImmediatelyAndOnce()
    {
        int calls = 0;
        int status = 0;

        FeedProxy::fetch("https://evil.example.com/", [&](HttpResponse response)
                         {
                             ++calls;
                             status = response.status;
                         },
                         this);

        QCOMPARE(calls, 1);
        QCOMPARE(status, 400);
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxProxy)

#include "tst_phonebox_proxy.moc"
