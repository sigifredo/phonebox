

// own
#include <ControlDeck.hpp>
#include <DeckActions.hpp>
#include <SleepTimer.hpp>

// qt
#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

class TstPhoneboxControlDeck : public QObject
{
    Q_OBJECT

private slots:
    void fadesOnlyInTheLastThirtySeconds()
    {
        QCOMPARE(SleepTimer::fadeFactor(120000), 1.0);
        QCOMPARE(SleepTimer::fadeFactor(30000), 1.0);
        QCOMPARE(SleepTimer::fadeFactor(15000), 0.5);
        QCOMPARE(SleepTimer::fadeFactor(-5), 0.0);
    }

    void groupsStreamsByApplication()
    {
        AppAudio::Stream first;
        AppAudio::Stream second;
        AppAudio::Stream other;

        first.binary = QStringLiteral("brave");
        first.name = QStringLiteral("Brave");
        first.volume = 40;
        first.muted = true;
        second.binary = QStringLiteral("brave");
        second.name = QStringLiteral("Brave");
        second.volume = 70;
        other.name = QStringLiteral("Spotify");
        other.volume = 10;

        const QJsonArray apps = ControlDeck::applications({first, second, other});

        QCOMPARE(apps.size(), 2);
        QCOMPARE(apps[0].toObject().value("id").toString(), QStringLiteral("application:brave"));
        // el volumen más alto, y silenciada solo si todas lo están
        QCOMPARE(apps[0].toObject().value("volume").toInt(), 70);
        QVERIFY(!apps[0].toObject().value("muted").toBool());
        QCOMPARE(apps[1].toObject().value("id").toString(), QStringLiteral("application:spotify"));
    }

    void keepsATimerUntilItIsCancelled()
    {
        SleepTimer &timer = SleepTimer::instance();

        timer.set(QStringLiteral("nadie"), 5);
        QCOMPARE(timer.json().size(), 1);
        QCOMPARE(timer.json()[0].toObject().value("id").toString(), QStringLiteral("nadie"));
        timer.set(QStringLiteral("nadie"), 0);
        QCOMPARE(timer.json().size(), 0);
    }

    void oscPacketIsPaddedAndBigEndian()
    {
        const QByteArray packet = DeckActions::oscPacket(QStringLiteral("/vol"), 1.0f);

        QCOMPARE(packet.size(), 16);
        QCOMPARE(packet.left(4), QByteArray("/vol"));
        QCOMPARE(packet.mid(8, 4), QByteArray(",f\0\0", 4));
        QCOMPARE(packet.right(4), QByteArray("\x3f\x80\x00\x00", 4));
        QVERIFY(DeckActions::oscPacket(QStringLiteral("sin barra"), 1.0f).isEmpty());
        QVERIFY(DeckActions::oscPacket(QStringLiteral("/con espacio"), 1.0f).isEmpty());
    }

    void playerArgumentsClampTheVolume()
    {
        QVERIFY(DeckActions::playerArguments(QStringLiteral("ffplay"), QStringLiteral("a.mp3"), 500).contains(QStringLiteral("100")));
        QVERIFY(DeckActions::playerArguments(QStringLiteral("mpv"), QStringLiteral("a.mp3"), -5).contains(QStringLiteral("--volume=0")));
        QCOMPARE(DeckActions::playerArguments(QStringLiteral("vlc"), QStringLiteral("a.mp3"), 50).last(), QStringLiteral("a.mp3"));
    }

    void powerNeedsTheSettingAndATwoStepConfirmation()
    {
        const QJsonObject off;
        const QJsonObject on{{"controls", QJsonObject{{"allowPower", true}}}};

        QVERIFY(!ControlDeck::command(QStringLiteral("power-arm"), QStringLiteral("shutdown"), {}, -1, -1, off).value(QStringLiteral("ok")).toBool());
        QVERIFY(!ControlDeck::command(QStringLiteral("power-arm"), QStringLiteral("explode"), {}, -1, -1, on).value(QStringLiteral("ok")).toBool());

        const QJsonObject armed = ControlDeck::command(QStringLiteral("power-arm"), QStringLiteral("shutdown"), {}, -1, -1, on);

        QVERIFY(armed.value(QStringLiteral("ok")).toBool());
        QVERIFY(!armed.value(QStringLiteral("lease")).toString().isEmpty());
        // confirmar de inmediato (antes de 1,5 s) o con otro código no apaga nada
        QVERIFY(!ControlDeck::command(QStringLiteral("power"), QStringLiteral("shutdown"), {}, -1, -1, on, armed.value(QStringLiteral("lease")).toString()).value(QStringLiteral("ok")).toBool());
        QVERIFY(!ControlDeck::command(QStringLiteral("power"), QStringLiteral("shutdown"), {}, -1, -1, on, QStringLiteral("otro")).value(QStringLiteral("ok")).toBool());
    }

    void readsDevicesAndSkipsMonitors()
    {
        const QString text = QStringLiteral(
            "Source #1\n\tName: out.monitor\n\tDescription: Monitor\n\tMute: no\n\tVolume: front-left: 65536 / 100% / 0.00 dB\n"
            "Source #2\n\tName: mic\n\tDescription: Microfono\n\tMute: yes\n\tVolume: front-left: 32768 / 50% / -18.06 dB,   front-right: 32768 / 50% / -18.06 dB\n");
        const QList<ControlDeck::Device> devices = ControlDeck::parseDevices(text, false, QStringLiteral("mic"));

        QCOMPARE(devices.size(), 1);
        QCOMPARE(devices[0].name, QStringLiteral("Microfono"));
        QCOMPARE(devices[0].volume, 50);
        QCOMPARE(devices[0].channels, 2);
        QVERIFY(devices[0].muted);
        QVERIFY(devices[0].isDefault);
        QVERIFY(!devices[0].output);
    }

    void refusesAnEmptyCommand()
    {
        QVERIFY(!ControlDeck::command(QStringLiteral("session"), QStringLiteral("application:x"), QString(), -1, -1, {}).value("ok").toBool());
        QVERIFY(!ControlDeck::command(QStringLiteral("session"), QStringLiteral("application:x"), QString(), 500, -1, {}).value("ok").toBool());
        QVERIFY(!ControlDeck::command(QStringLiteral("nada"), QStringLiteral("x"), QString(), 10, -1, {}).value("ok").toBool());
    }
};

QTEST_MAIN(TstPhoneboxControlDeck)

#include "tst_phonebox_controldeck.moc"
