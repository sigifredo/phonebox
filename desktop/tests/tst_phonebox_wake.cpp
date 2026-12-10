

// own
#include <WakeOnLan.hpp>

// qt
#include <QTest>

class TstPhoneboxWake : public QObject
{
    Q_OBJECT

private:
    static WakeOnLan::Nic nic(const QString &address, const QString &broadcast, const QString &mac, bool wired = true)
    {
        QByteArray bytes;

        WakeOnLan::parseMac(mac, bytes);

        return {QStringLiteral("eth"), QHostAddress(address), QHostAddress(broadcast), bytes, wired};
    }

private slots:
    void adapterEligibility()
    {
        const QHostAddress mask("255.255.255.0");
        const QHostAddress lan("192.168.1.20");

        QVERIFY(WakeOnLan::isEligible("Ethernet eth0", true, false, lan, mask));
        QVERIFY(!WakeOnLan::isEligible("eth0", true, true, lan, mask));
        QVERIFY(!WakeOnLan::isEligible("Tailscale tailscale0", true, false, lan, mask));
        QVERIFY(!WakeOnLan::isEligible("docker0", true, false, lan, mask));
        QVERIFY(!WakeOnLan::isEligible("veth12ab34", true, false, lan, mask));
        QVERIFY(!WakeOnLan::isEligible("br-0123456789ab", true, false, lan, mask));
        QVERIFY(!WakeOnLan::isEligible("wg0", true, false, lan, mask));
        QVERIFY(!WakeOnLan::isEligible("eth0", true, false, QHostAddress("8.8.8.8"), mask));
        QVERIFY(!WakeOnLan::isEligible("eth0", true, false, lan, QHostAddress("255.255.255.255")));
        QVERIFY(!WakeOnLan::isEligible("vEthernet (WSL)", false, false, lan, mask));
        // Un conmutador externo de Hyper-V con puerta de enlace sí vale.
        QVERIFY(WakeOnLan::isEligible("Hyper-V Virtual Ethernet Adapter vEthernet (External)", true, false, lan, mask));
    }

    void arguments()
    {
        QByteArray mac;
        QHostAddress broadcast;

        QVERIFY(WakeOnLan::parseArgs("AA:BB:CC:DD:EE:FF", mac, broadcast).isEmpty());
        QVERIFY(broadcast.isNull());
        QVERIFY(WakeOnLan::parseArgs("AA:BB:CC:DD:EE:FF 192.168.1.255", mac, broadcast).isEmpty());
        QCOMPARE(broadcast, QHostAddress("192.168.1.255"));
        QVERIFY(WakeOnLan::parseArgs("AA:BB:CC:DD:EE:FF 255.255.255.255", mac, broadcast).isEmpty());

        QVERIFY(!WakeOnLan::parseArgs("", mac, broadcast).isEmpty());
        QVERIFY(!WakeOnLan::parseArgs("nada", mac, broadcast).isEmpty());
        QVERIFY(WakeOnLan::parseArgs("AA:BB:CC:DD:EE:FF 8.8.8.8", mac, broadcast).contains("local broadcast"));
        QVERIFY(WakeOnLan::parseArgs("AA:BB:CC:DD:EE:FF 192.168.1", mac, broadcast).contains("local broadcast"));
        QVERIFY(WakeOnLan::parseArgs("AA:BB:CC:DD:EE:FF 1", mac, broadcast).contains("local broadcast"));
        QVERIFY(WakeOnLan::parseArgs("AA:BB:CC:DD:EE:FF 10.0.0.255 extra", mac, broadcast).contains("too many"));
    }

    void localMacsPutWiredFirst()
    {
        const QList<WakeOnLan::Nic> nics{nic("192.168.1.20", "192.168.1.255", "11:22:33:44:55:66", false), nic("192.168.1.21", "192.168.1.255", "AA:BB:CC:DD:EE:01"), nic("10.0.0.2", "10.0.0.255", "AA:BB:CC:DD:EE:01")};

        QCOMPARE(WakeOnLan::localMacs(nics), (QStringList{"AA:BB:CC:DD:EE:01", "11:22:33:44:55:66"}));
    }

    void macFormats()
    {
        QByteArray mac;

        QVERIFY(WakeOnLan::parseMac("AA:BB:CC:DD:EE:FF", mac));
        QCOMPARE(WakeOnLan::formatMac(mac), QStringLiteral("AA:BB:CC:DD:EE:FF"));
        QVERIFY(WakeOnLan::parseMac("aa-bb-cc-dd-ee-0f", mac));
        QCOMPARE(WakeOnLan::formatMac(mac), QStringLiteral("AA:BB:CC:DD:EE:0F"));
        QVERIFY(WakeOnLan::parseMac(" aabbccddee11 ", mac));

        QVERIFY(!WakeOnLan::parseMac("", mac));
        QVERIFY(!WakeOnLan::parseMac("AA:BB:CC", mac));
        QVERIFY(!WakeOnLan::parseMac("GG:BB:CC:DD:EE:FF", mac));
        QVERIFY(!WakeOnLan::parseMac("00:00:00:00:00:00", mac));
        QVERIFY(!WakeOnLan::parseMac("FF:FF:FF:FF:FF:FF", mac));
    }

    void magicPacket()
    {
        QByteArray mac;

        WakeOnLan::parseMac("01:02:03:04:05:06", mac);

        const QByteArray packet = WakeOnLan::buildPacket(mac);

        QCOMPARE(packet.size(), 102);
        QCOMPARE(packet.left(6), QByteArray(6, '\xFF'));
        QCOMPARE(packet.mid(6, 6), mac);
        QCOMPARE(packet.right(6), mac);
    }

    void refusesWhatIsNotLocal()
    {
        const auto send = [](const QHostAddress &, const QHostAddress &, const QByteArray &, QString &) { return true; };
        const QList<WakeOnLan::Nic> nics{nic("192.168.1.20", "192.168.1.255", "11:22:33:44:55:66")};

        QVERIFY(WakeOnLan::wake("AA:BB:CC:DD:EE:FF 10.9.9.255", nics, send).contains("is not the broadcast address"));
        QVERIFY(WakeOnLan::wake("AA:BB:CC:DD:EE:FF", {}, send).contains("no network interface"));
        QVERIFY(WakeOnLan::wake("mala", nics, send).contains("not a valid MAC"));
    }

    void reportsTheFirstErrorWhenNothingLeaves()
    {
        const auto send = [](const QHostAddress &, const QHostAddress &, const QByteArray &, QString &error)
        {
            error = QStringLiteral("sin red");

            return false;
        };

        QCOMPARE(WakeOnLan::wake("AA:BB:CC:DD:EE:FF", {nic("192.168.1.20", "192.168.1.255", "11:22:33:44:55:66")}, send), QStringLiteral("sin red"));
    }

    void sendsToEachNetworkAndRepeats()
    {
        QList<QPair<QString, QString>> sent;
        const auto send = [&](const QHostAddress &from, const QHostAddress &to, const QByteArray &packet, QString &)
        {
            Q_UNUSED(packet)
            sent.append({from.toString(), to.toString()});

            return true;
        };

        QVERIFY(WakeOnLan::wake("AA:BB:CC:DD:EE:FF", {nic("192.168.1.20", "192.168.1.255", "11:22:33:44:55:66")}, send).isEmpty());
        QCOMPARE(sent.size(), 3 * 2);
        QCOMPARE(sent.first().second, QStringLiteral("192.168.1.255"));
        QCOMPARE(sent[1].second, QStringLiteral("255.255.255.255"));

        sent.clear();

        QVERIFY(WakeOnLan::wake("AA:BB:CC:DD:EE:FF 192.168.1.255", {nic("192.168.1.20", "192.168.1.255", "11:22:33:44:55:66")}, send).isEmpty());
        QCOMPARE(sent.size(), 3);
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxWake)

#include "tst_phonebox_wake.moc"
