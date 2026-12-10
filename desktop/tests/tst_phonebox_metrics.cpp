

// own
#include <SystemMonitor.hpp>

// qt
#include <QTest>

class TstPhoneboxMetrics : public QObject
{
    Q_OBJECT

private slots:
    void sampleHasTheShapeThePanelExpects()
    {
        SystemMonitor monitor;

        monitor.sample();
        QTest::qWait(50);
        monitor.sample();

        const QJsonObject pc = monitor.read();

        for (const char *key : {"cpu", "cpuTemp", "cpuName", "ramUsedGb", "ramTotalGb", "gpu", "netDownBps", "netUpBps", "disks", "uptimeSec", "gpus", "seq", "runId", "swapUsedGb", "swapTotalGb"})
            QVERIFY2(pc.contains(QLatin1String(key)), key);

        QVERIFY(pc.value("ramTotalGb").toDouble() > 0);
        QVERIFY(pc.value("ramUsedGb").toDouble() <= pc.value("ramTotalGb").toDouble());
        QVERIFY(pc.value("uptimeSec").toDouble() > 0);
        QCOMPARE(pc.value("seq").toDouble(), 2.0);
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxMetrics)

#include "tst_phonebox_metrics.moc"
