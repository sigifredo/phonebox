

// own
#include <AdbClient.hpp>
#include <ConfigStore.hpp>
#include <WifiAdb.hpp>

// qt
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxWifiAdb : public QObject
{
    Q_OBJECT

private slots:
    void acceptsLocalAndTailscaleAddressesOnly()
    {
        QString address;

        QVERIFY(WifiAdb::parseEndpoint(QStringLiteral(" 192.168.1.20:37000 "), address));
        QCOMPARE(address, QStringLiteral("192.168.1.20:37000"));
        QVERIFY(WifiAdb::parseEndpoint(QStringLiteral("10.0.0.5:5555"), address));
        QVERIFY(WifiAdb::parseEndpoint(QStringLiteral("172.16.0.9:1"), address));
        QVERIFY(WifiAdb::parseEndpoint(QStringLiteral("100.100.1.2:5555"), address));
        QVERIFY(WifiAdb::parseEndpoint(QStringLiteral("[fe80::1]:5555"), address));
        QVERIFY(!WifiAdb::parseEndpoint(QStringLiteral("8.8.8.8:5555"), address));
        QVERIFY(!WifiAdb::parseEndpoint(QStringLiteral("172.32.0.1:5555"), address));
        QVERIFY(!WifiAdb::parseEndpoint(QStringLiteral("100.128.0.1:5555"), address));
        QVERIFY(!WifiAdb::parseEndpoint(QStringLiteral("0.0.0.0:5555"), address));
        QVERIFY(!WifiAdb::parseEndpoint(QStringLiteral("192.168.001.20:5555"), address));
        QVERIFY(!WifiAdb::parseEndpoint(QStringLiteral("192.168.1.20:0"), address));
        QVERIFY(!WifiAdb::parseEndpoint(QStringLiteral("192.168.1.20:70000"), address));
        QVERIFY(!WifiAdb::parseEndpoint(QStringLiteral("host.local:5555"), address));
        QVERIFY(!WifiAdb::parseEndpoint(QStringLiteral("192.168.1.20"), address));
        QVERIFY(address.isEmpty());
    }

    void codeIsSixDigits()
    {
        QVERIFY(WifiAdb::isCode(QStringLiteral("012345")));
        QVERIFY(!WifiAdb::isCode(QStringLiteral("12345")));
        QVERIFY(!WifiAdb::isCode(QStringLiteral("12345a")));
        QVERIFY(!WifiAdb::isCode(QStringLiteral("١٢٣٤٥٦")));
    }

    void readsAdbOutput()
    {
        QVERIFY(WifiAdb::pairFailure(QStringLiteral("Successfully paired to 192.168.1.20:37000 [guid=adb-x]")).isEmpty());
        QCOMPARE(WifiAdb::pairFailure(QStringLiteral("Failed: Wrong password or password and ...: Wrong password")), QStringLiteral("wrongCode"));
        QCOMPARE(WifiAdb::pairFailure(QStringLiteral("Unable to start pairing client.")), QStringLiteral("unreachable"));
        QVERIFY(WifiAdb::connectFailure(QStringLiteral("already connected to 10.0.0.5:5555\n")).isEmpty());
        QCOMPARE(WifiAdb::connectFailure(QStringLiteral("failed to authenticate to 10.0.0.5:5555")), QStringLiteral("notPaired"));
        QCOMPARE(WifiAdb::connectFailure(QStringLiteral("failed to connect to '10.0.0.5:5555': Connection refused")), QStringLiteral("unreachable"));
        QCOMPARE(WifiAdb::connectFailure(QStringLiteral("algo raro")), QStringLiteral("connectFailed"));
    }

    void badInputNeverStartsAdb()
    {
        QTemporaryDir dir;
        ConfigStore store(dir.filePath(QStringLiteral("config.json")));
        WifiAdb wifi(store);
        QString kind;

        wifi.pair(QStringLiteral("8.8.8.8:1"), QStringLiteral("123456"), [&kind](WifiAdb::Outcome outcome) { kind = outcome.kind; });
        QCOMPARE(kind, QStringLiteral("address"));
        wifi.pair(QStringLiteral("192.168.1.2:1"), QStringLiteral("12"), [&kind](WifiAdb::Outcome outcome) { kind = outcome.kind; });
        QCOMPARE(kind, QStringLiteral("code"));
    }

    void connectToNothingReportsUnreachable()
    {
        if (AdbClient::find(QString()).isEmpty())
            QSKIP("adb no está instalado");

        QTemporaryDir dir;
        ConfigStore store(dir.filePath(QStringLiteral("config.json")));
        WifiAdb wifi(store);
        QString kind = QStringLiteral("pending");
        bool done = false;

        wifi.connectTo(QStringLiteral("127.0.0.1:1"), [&](WifiAdb::Outcome outcome) {
            kind = outcome.kind;
            done = true;
        });
        QTRY_VERIFY_WITH_TIMEOUT(done, 20000);
        QCOMPARE(kind, QStringLiteral("unreachable"));
    }
};

QTEST_MAIN(TstPhoneboxWifiAdb)

#include "tst_phonebox_wifiadb.moc"
