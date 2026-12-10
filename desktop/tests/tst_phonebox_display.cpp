

// own
#include <DisplayPage.hpp>

// qt
#include <QApplication>
#include <QCheckBox>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>

class TstPhoneboxDisplay : public QObject
{
    Q_OBJECT

private slots:
    void editingSignalsChange()
    {
        DisplayPage page;
        QSignalSpy spy(&page, &SettingsPage::changed);

        page.load({});
        page.findChildren<QCheckBox *>().first()->click();

        QCOMPARE(spy.count(), 1);
    }

    void roundTripKeepsUnknownFields()
    {
        DisplayPage page;
        const QJsonObject config{{"display", QJsonObject{{"eInk", true}, {"weekStart", "sunday"}, {"widgetFill", 80}, {"wallpaper", QJsonObject{{"dim", 45}}}, {"futuro", 7}}},
                                 {"night", QJsonObject{{"enabled", false}, {"start", "22:00"}, {"end", "06:30"}, {"brightness", 0.1}}},
                                 {"weather", QJsonObject{{"city", "Madrid"}, {"lat", 40.4}, {"lon", -3.7}, {"unit", "fahrenheit"}}},
                                 {"otra", 1}};
        QJsonObject out = config;

        page.load(config);
        page.store(out);

        const QJsonObject display = out.value("display").toObject();

        QCOMPARE(display.value("eInk").toBool(), true);
        QCOMPARE(display.value("weekStart").toString(), QStringLiteral("sunday"));
        QCOMPARE(display.value("widgetFill").toInt(), 80);
        QCOMPARE(display.value("wallpaper").toObject().value("dim").toInt(), 45);
        QCOMPARE(display.value("futuro").toInt(), 7);
        QCOMPARE(out.value("night").toObject().value("start").toString(), QStringLiteral("22:00"));
        QCOMPARE(out.value("night").toObject().value("enabled").toBool(), false);
        QCOMPARE(out.value("weather").toObject().value("city").toString(), QStringLiteral("Madrid"));
        QCOMPARE(out.value("weather").toObject().value("unit").toString(), QStringLiteral("fahrenheit"));
        QCOMPARE(out.value("otra").toInt(), 1);
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");

    QApplication app(argc, argv);
    TstPhoneboxDisplay test;

    return QTest::qExec(&test, argc, argv);
}

#include "tst_phonebox_display.moc"
