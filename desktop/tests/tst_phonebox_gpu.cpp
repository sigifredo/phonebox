

// own
#include <GpuMonitor.hpp>

// qt
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxGpu : public QObject
{
    Q_OBJECT

private:
    static void write(const QString &path, const QString &text)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());

        QFile file(path);

        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text.toUtf8());
    }

private slots:
    void anUnavailableValueIsEmpty()
    {
        const auto names = GpuMonitor::parseNvidiaNames(QStringLiteral("0, Card, 1\n"));
        GpuMonitor::Gpu gpu;
        int index = 0;

        QVERIFY(GpuMonitor::parseNvidiaLine(QStringLiteral("0, 5, 40, [N/A], [N/A], 100, 2048, [N/A], 300, 400"), names, index, gpu));
        QVERIFY(std::isnan(gpu.power));
        QVERIFY(std::isnan(gpu.fan));
        QCOMPARE(gpu.util, 5.0);
    }

    void readsAnAmdCardFromSysfs()
    {
        QTemporaryDir root;
        const QString dev = root.filePath(QStringLiteral("card0/device"));

        write(dev + QStringLiteral("/vendor"), QStringLiteral("0x1002\n"));
        write(dev + QStringLiteral("/product_name"), QStringLiteral("Radeon RX 6800 XT\n"));
        write(dev + QStringLiteral("/gpu_busy_percent"), QStringLiteral("42\n"));
        write(dev + QStringLiteral("/mem_info_vram_total"), QString::number(16LL * 1024 * 1024 * 1024));
        write(dev + QStringLiteral("/mem_info_vram_used"), QString::number(4LL * 1024 * 1024 * 1024));
        write(dev + QStringLiteral("/pp_dpm_sclk"), QStringLiteral("0: 500Mhz\n1: 1800Mhz *\n"));
        write(dev + QStringLiteral("/hwmon/hwmon3/temp1_input"), QStringLiteral("61000\n"));
        write(dev + QStringLiteral("/hwmon/hwmon3/temp1_label"), QStringLiteral("edge\n"));
        write(dev + QStringLiteral("/hwmon/hwmon3/temp2_input"), QStringLiteral("75000\n"));
        write(dev + QStringLiteral("/hwmon/hwmon3/temp2_label"), QStringLiteral("junction\n"));
        write(dev + QStringLiteral("/hwmon/hwmon3/power1_average"), QStringLiteral("120500000\n"));
        write(dev + QStringLiteral("/hwmon/hwmon3/power1_cap"), QStringLiteral("250000000\n"));
        // una NVIDIA la lee nvidia-smi, no sysfs
        write(root.filePath(QStringLiteral("card1/device/vendor")), QStringLiteral("0x10de\n"));

        const QList<GpuMonitor::Gpu> cards = GpuMonitor::readSysfs(root.path());

        QCOMPARE(cards.size(), 1);
        QCOMPARE(cards[0].name, QStringLiteral("AMD Radeon RX 6800 XT"));
        QCOMPARE(cards[0].util, 42.0);
        QCOMPARE(cards[0].temp, 61.0);
        QCOMPARE(cards[0].hotSpot, 75.0);
        QCOMPARE(cards[0].power, 120.5);
        QCOMPARE(cards[0].powerLimit, 250.0);
        QCOMPARE(cards[0].vramUsed, 4.0);
        QCOMPARE(cards[0].clock, 1800.0);
        QVERIFY(!cards[0].integrated);
    }

    void readsAnNvidiaLine()
    {
        const auto names = GpuMonitor::parseNvidiaNames(QStringLiteral("0, NVIDIA GeForce GTX 1660 SUPER, 570.181\n1, Tesla T4, [N/A]\n"));
        GpuMonitor::Gpu gpu;
        int index = -1;

        QCOMPARE(names.size(), 2);
        QCOMPARE(names[0].second, QStringLiteral("570.181"));
        QVERIFY(names[1].second.isEmpty());
        QVERIFY(GpuMonitor::parseNvidiaLine(QStringLiteral("0, 32, 53, 18.32, 125.00, 1046, 6144, 0, 780, 810"), names, index, gpu));
        QCOMPARE(index, 0);
        QCOMPARE(gpu.name, QStringLiteral("NVIDIA GeForce GTX 1660 SUPER"));
        QCOMPARE(gpu.util, 32.0);
        QCOMPARE(gpu.vramTotal, 6.0);
        QCOMPARE(gpu.memClock, 810.0);
        QVERIFY(!GpuMonitor::parseNvidiaLine(QStringLiteral("0, 32, 53"), names, index, gpu));
    }

    void readsOnlyWhenAWidgetNeedsTheGpu()
    {
        const auto config = [](const QString &widget) { return QJsonDocument::fromJson(QStringLiteral(R"({"pages":[{"enabled":true,"widgets":[%1]}]})").arg(widget).toUtf8()).object(); };

        QVERIFY(GpuMonitor::widgetShown(config(QStringLiteral(R"({"type":"gpu"})"))));
        QVERIFY(GpuMonitor::widgetShown(config(QStringLiteral(R"({"type":"gauge","options":{"metric":"gputemp"}})"))));
        QVERIFY(GpuMonitor::widgetShown(config(QStringLiteral(R"({"type":"chart","options":{"metrics":["cpu","vram"]}})"))));
        QVERIFY(!GpuMonitor::widgetShown(config(QStringLiteral(R"({"type":"stat","options":{"metric":"cpu"}})"))));
        QVERIFY(!GpuMonitor::widgetShown(config(QStringLiteral(R"({"type":"clock"})"))));
    }
};

QTEST_MAIN(TstPhoneboxGpu)

#include "tst_phonebox_gpu.moc"
