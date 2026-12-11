

// own
#include <AudioEqualizer.hpp>

// qt
#include <QTest>

class TstPhoneboxEqualizer : public QObject
{
    Q_OBJECT

private slots:
    void clampsToTheLimitInHalfDecibels()
    {
        QCOMPARE(AudioEqualizer::clamp(99), 12.0);
        QCOMPARE(AudioEqualizer::clamp(-99), -12.0);
        QCOMPARE(AudioEqualizer::clamp(3.3), 3.5);
        QCOMPARE(AudioEqualizer::clamp(std::nan("")), 0.0);
    }

    void configChainsTenBandsPerSide()
    {
        const QString text = AudioEqualizer::buildConfig(QList<double>(10, 1.0), QStringLiteral("alsa\"out"));

        QCOMPARE(text.count(QStringLiteral("label = bq_peaking")), 20);
        QCOMPARE(text.count(QStringLiteral("input = \"eqL")), 9);
        QVERIFY(text.contains(QStringLiteral("outputs = [ \"eqL9:Out\" \"eqR9:Out\" ]")));
        QVERIFY(text.contains(QStringLiteral("target.object = \"alsa\\\"out\"")));
        QVERIFY(!AudioEqualizer::buildConfig(QList<double>(10, 0.0), QString()).contains(QStringLiteral("target.object")));
    }

    void findsTheSinkNode()
    {
        const QByteArray dump = R"([{"id":5,"type":"PipeWire:Interface:Node","info":{"props":{"node.name":"other"}}},{"id":82,"type":"PipeWire:Interface:Node","info":{"props":{"node.name":"phonebox_eq_sink"}}}])";

        QCOMPARE(AudioEqualizer::nodeIdIn(dump), 82);
        QCOMPARE(AudioEqualizer::nodeIdIn(QByteArray("no es json")), -1);
    }

    void paramsCoverBothChannels()
    {
        QList<double> gains(10, 0.0);

        gains[3] = -4.5;

        const QString text = AudioEqualizer::paramsFor(gains);

        QVERIFY(text.contains(QStringLiteral("\"eqL3:Gain\" -4.5")));
        QVERIFY(text.contains(QStringLiteral("\"eqR3:Gain\" -4.5")));
        QCOMPARE(text.count(QStringLiteral(":Gain")), 20);
    }

    void readsTheStartTimeFromProcStat()
    {
        // el nombre puede llevar espacios y paréntesis: se cuenta desde el último «)»
        const QByteArray stat = "123 (pipe (wire)) S 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 424242 20";

        QCOMPARE(AudioEqualizer::startTicksIn(stat), qint64(424242));
        QCOMPARE(AudioEqualizer::startTicksIn(QByteArray("basura")), qint64(-1));
    }

    void recognisesItsOwnProcess()
    {
        const QByteArray ours = QByteArray("/usr/bin/pipewire\0-c\0/x/equalizer.conf\0", 40);

        QVERIFY(AudioEqualizer::commandLineIsOurs(ours, QStringLiteral("/x/equalizer.conf")));
        QVERIFY(!AudioEqualizer::commandLineIsOurs(ours, QStringLiteral("/otro.conf")));
        QVERIFY(!AudioEqualizer::commandLineIsOurs(QByteArray("/usr/bin/pipewire\0-c\0filter-chain.conf\0", 38), QStringLiteral("/x/equalizer.conf")));
    }
};

QTEST_MAIN(TstPhoneboxEqualizer)

#include "tst_phonebox_equalizer.moc"
