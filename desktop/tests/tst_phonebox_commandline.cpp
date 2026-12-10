

// own
#include <CommandLine.hpp>

// qt
#include <QTest>

class TstPhoneboxCommandLine : public QObject
{
    Q_OBJECT

private slots:
    void defaults()
    {
        const CommandLine options = CommandLine::parse({"PhoneBoxAgent"});

        QVERIFY(options.error.isEmpty());
        QCOMPARE(options.port, 8765);
        QVERIFY(!options.restart);
        QVERIFY(!options.printInstallDir);
    }

    void readsEveryOption()
    {
        const CommandLine options = CommandLine::parse({"PhoneBoxAgent", "--port", "9000", "--config", "x.json", "--restart", "--print-install-dir", "--write-ignored-usb", "out.txt"});

        QVERIFY(options.error.isEmpty());
        QCOMPARE(options.port, 9000);
        QCOMPARE(options.configPath, QStringLiteral("x.json"));
        QVERIFY(options.restart);
        QVERIFY(options.printInstallDir);
        QCOMPARE(options.writeIgnoredUsb, QStringLiteral("out.txt"));
    }

    void refusesABadPort()
    {
        QVERIFY(!CommandLine::parse({"PhoneBoxAgent", "--port", "80"}).error.isEmpty());
        QVERIFY(!CommandLine::parse({"PhoneBoxAgent", "--port", "abc"}).error.isEmpty());
        QVERIFY(!CommandLine::parse({"PhoneBoxAgent", "--port"}).error.isEmpty());
        QVERIFY(!CommandLine::parse({"PhoneBoxAgent", "--config"}).error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxCommandLine)

#include "tst_phonebox_commandline.moc"
