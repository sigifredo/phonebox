

// own
#include <BrowserGuard.hpp>
#include <Lan.hpp>
#include <UsbLink.hpp>

// qt
#include <QTest>

class TstPhoneboxAccess : public QObject
{
    Q_OBJECT

private:
    static QJsonObject lan(bool enabled = true, const QString &token = QStringLiteral("phone-key"), const QString &webhook = QStringLiteral("hook-key"))
    {
        return QJsonObject{{"enabled", enabled}, {"token", token}, {"webhookToken", webhook}};
    }

private slots:
    void browserGuardOnlyAllowsPageNavigation()
    {
        QVERIFY(!BrowserGuard::isForeign("", "", "GET", "/api/state"));
        QVERIFY(!BrowserGuard::isForeign("same-origin", "cors", "GET", "/api/state"));
        QVERIFY(BrowserGuard::isForeign("cross-site", "no-cors", "GET", "/api/run/x"));
        QVERIFY(!BrowserGuard::isForeign("cross-site", "navigate", "GET", "/"));
        QVERIFY(BrowserGuard::isForeign("cross-site", "navigate", "GET", "/api/state"));
    }

    void lanAllowsOnlyThePhoneApi()
    {
        QVERIFY(Lan::allowedOverLan("/api/state"));
        QVERIFY(Lan::allowedOverLan("/api/STATE/x"));
        QVERIFY(Lan::allowedOverLan("/api/run/abc"));
        QVERIFY(Lan::allowedOverLan("/api/push"));
        QVERIFY(!Lan::allowedOverLan("/api/settings"));
        QVERIFY(!Lan::allowedOverLan("/api/statex"));
        QVERIFY(!Lan::allowedOverLan("/api/pair/start"));
        QVERIFY(Lan::allowedOverLan("/api/pair/claim"));
        QVERIFY(Lan::allowedOverLan("/api/hooks/copilot/permission/abc"));
        QVERIFY(!Lan::allowedOverLan("/api/hooks/copilot/permission/history"));
    }

    void lanKeys()
    {
        QCOMPARE(Lan::authorize(lan(), "GET", "/api/state", "", "Bearer phone-key", {}), Lan::Access::Phone);
        QCOMPARE(Lan::authorize(lan(), "GET", "/api/state", "", "Bearer hook-key", {}), Lan::Access::Denied);
        QCOMPARE(Lan::authorize(lan(), "POST", "/api/push/x", "", "Bearer hook-key", {}), Lan::Access::Webhook);
        QCOMPARE(Lan::authorize(lan(), "POST", "/api/notify", "", {}, "hook-key"), Lan::Access::Webhook);
        QCOMPARE(Lan::authorize(lan(), "POST", "/api/pair/claim", "", {}, {}), Lan::Access::PairingClaim);
        QCOMPARE(Lan::authorize(lan(), "POST", "/api/pair/request", "", {}, {}), Lan::Access::PairingClaim);
        QCOMPARE(Lan::authorize(lan(), "POST", "/api/pair/poll", "", {}, {}), Lan::Access::PairingClaim);
        QCOMPARE(Lan::authorize(lan(), "GET", "/api/pair/poll", "", {}, {}), Lan::Access::Denied);
        QCOMPARE(Lan::authorize(lan(), "GET", "/api/state", "https://x.example", "Bearer phone-key", {}), Lan::Access::Denied);
        QCOMPARE(Lan::authorize(lan(false), "GET", "/api/state", "", "Bearer phone-key", {}), Lan::Access::Denied);
        // la misma clave en las dos: no vale como clave del teléfono
        QCOMPARE(Lan::authorize(lan(true, "same", "same"), "GET", "/api/state", "", "Bearer same", {}), Lan::Access::Denied);
    }

    void usbKeyHandling()
    {
        const QString key(40, QLatin1Char('k'));
        UsbLink usb(1234, "pin");

        QCOMPARE(usb.authorize("GET", "/api/state", "", "Bearer " + key), UsbLink::Access::Unauthorized);
        QVERIFY(usb.takeUnknownKey());
        QVERIFY(!usb.takeUnknownKey());

        usb.setKey("SERIAL", key);

        QCOMPARE(usb.authorize("GET", "/api/state", "", "Bearer " + key), UsbLink::Access::Allowed);
        QCOMPARE(usb.authorize("GET", "/api/state", "https://x.example", "Bearer " + key), UsbLink::Access::Forbidden);
        QCOMPARE(usb.authorize("GET", "/api/settings", "", "Bearer " + key), UsbLink::Access::Forbidden);
        QCOMPARE(usb.authorize("GET", "/api/proxy", "", "Bearer " + key), UsbLink::Access::Allowed);
        QCOMPARE(usb.authorize("POST", "/api/proxy", "", "Bearer " + key), UsbLink::Access::Forbidden);

        usb.retain({});

        QVERIFY(!usb.hasKey("SERIAL"));
    }

    void usbParsing()
    {
        const QString key(40, QLatin1Char('a'));

        QCOMPARE(UsbLink::parseKey("Row: 0 key=" + key + "\n"), key);
        QCOMPARE(UsbLink::parseKey("No result found."), QString());
        QCOMPARE(UsbLink::parseVersionName("    versionCode=12 minSdk=24\n    versionName=0.11.0\n"), QStringLiteral("0.11.0"));
        QVERIFY(UsbLink::ownsKeyProvider("  [net.oxog.phonebox.deskpanel.usb]:\n    Provider{1a2b net.oxog.phonebox.deskpanel/.UsbKeyProvider}"));
        QVERIFY(!UsbLink::ownsKeyProvider("  [net.oxog.phonebox.deskpanel.usb]:\n    Provider{1a2b com.evil.app/.UsbKeyProvider}"));
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxAccess)

#include "tst_phonebox_access.moc"
