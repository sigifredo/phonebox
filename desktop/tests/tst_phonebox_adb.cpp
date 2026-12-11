

// own
#include <AdbReverse.hpp>

// qt
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxAdb : public QObject
{
    Q_OBJECT

private:
    static QString readAll(const QString &path)
    {
        QFile file(path);

        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }

private slots:
    void deliversTheKeyAndSetsTheReverseRule()
    {
#if defined(Q_OS_WIN)
        QSKIP("el adb falso es un script de shell");
#endif
        QTemporaryDir dir;
        const QString key(40, QLatin1Char('k'));
        const QString state = dir.filePath(QStringLiteral("rules.txt"));
        const QString log = dir.filePath(QStringLiteral("calls.txt"));
        const QString fake = dir.filePath(QStringLiteral("adb"));

        QFile script(fake);

        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write(QStringLiteral(R"(#!/bin/sh
echo "$@" >> '%1'
case "$*" in
  devices) printf 'List of devices attached\nFAKE\tdevice\n' ;;
  *"reverse --list") cat '%2' 2>/dev/null ;;
  *"reverse tcp:8765 "*) echo "host-1 tcp:8765 $5" > '%2' ;;
  *"pm path"*) echo 'package:/data/app/x.apk' ;;
  *"dumpsys package"*) printf '  [net.oxog.phonebox.deskpanel.usb]:\n    Provider{1a2b net.oxog.phonebox.deskpanel/.UsbKeyProvider}\n' ;;
  *"content query"*) echo 'Row: 0 key=%3' ;;
esac
exit 0
)").arg(log, state, key).toUtf8());
        script.close();
        script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

        QFile config(dir.filePath(QStringLiteral("config.json")));

        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write(QJsonDocument(QJsonObject{{"adbPath", fake}}).toJson());
        config.close();

        ConfigStore store(config.fileName());
        UsbLink usb(4321, QStringLiteral("abc123"));
        AdbReverse adb(store, usb);

        adb.start();

        QTRY_VERIFY_WITH_TIMEOUT(usb.hasKey(QStringLiteral("FAKE")), 8000);
        QTRY_VERIFY_WITH_TIMEOUT(readAll(state).contains(QStringLiteral("tcp:8765 tcp:4321")), 8000);
        QTRY_VERIFY_WITH_TIMEOUT(readAll(log).contains(QStringLiteral("am start -n net.oxog.phonebox.deskpanel/.MainActivity")), 8000);

        QVERIFY(adb.connected());
        QCOMPARE(adb.devices(), QStringList{"FAKE"});
        QVERIFY(readAll(log).contains(QStringLiteral("fp:s:abc123")));
        QCOMPARE(usb.authorize("GET", "/api/state", "", "Bearer " + key), UsbLink::Access::Allowed);

        adb.stop();

        QVERIFY(readAll(log).contains(QStringLiteral("reverse --remove tcp:8765")));
    }

    void reportsAMissingAdb()
    {
        QTemporaryDir dir;
        QFile config(dir.filePath(QStringLiteral("config.json")));

        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write("{\"adbPath\": \"/no/existe/adb\"}");
        config.close();

        qputenv("PATH", "/no/existe");

        ConfigStore store(config.fileName());
        UsbLink usb(4321, QStringLiteral("abc123"));
        AdbReverse adb(store, usb);

        adb.start();
        QTRY_VERIFY_WITH_TIMEOUT(adb.status().contains(QStringLiteral("adb no encontrado")) || !adb.adbPath().isEmpty(), 5000);
        // Con un adb real en otro sitio (el SDK de Android) y un teléfono conectado sí conecta: solo se exige no conectar cuando de verdad no se encontró.
        if (adb.adbPath().isEmpty())
            QVERIFY(!adb.connected());

        adb.stop();
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxAdb)

#include "tst_phonebox_adb.moc"
