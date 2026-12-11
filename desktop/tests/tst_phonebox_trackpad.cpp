

// own
#include <Mouse.hpp>
#include <Trackpad.hpp>

// qt
#include <QJsonObject>
#include <QTest>

class TstPhoneboxTrackpad : public QObject
{
    Q_OBJECT

private:
    QStringList calls_;

private slots:
    void buttons()
    {
        Trackpad::execute(QJsonObject{{"type", "down"}});
        Trackpad::execute(QJsonObject{{"type", "mouseup"}});
        Trackpad::execute(QJsonObject{{"action", "rightclick"}});
        Trackpad::execute(QJsonObject{{"type", "click"}});

        QCOMPARE(calls_, (QStringList{QStringLiteral("down 0 0"), QStringLiteral("up 0 0"), QStringLiteral("rightclick 0 0"), QStringLiteral("click 0 0")}));
    }

    void cleanup() { Mouse::setSink({}); }

    void ignoresGesturesAndGarbage()
    {
        Trackpad::execute(QJsonObject{{"type", "swipe3up"}});
        Trackpad::execute(QJsonObject{{"type", "pinch"}});
        Trackpad::execute(QJsonObject{{"nothing", 1}});
        Trackpad::execute(QJsonObject{{"type", "move"}, {"dx", "no"}});

        QVERIFY(calls_.isEmpty());
    }

    void init()
    {
        calls_.clear();

        Mouse::setSink([this](const QString &name, int a, int b) { calls_.append(QStringLiteral("%1 %2 %3").arg(name).arg(a).arg(b)); });
    }

    void movesAndClamps()
    {
        Trackpad::execute(QJsonObject{{"type", "move"}, {"dx", 7.4}, {"dy", -9000}});
        Trackpad::execute(QJsonObject{{"type", "move"}, {"dx", 0}, {"dy", 0}});

        QCOMPARE(calls_, QStringList{QStringLiteral("move 7 -500")});
    }

    void scrollUsesDeltaAndHorizontal()
    {
        Trackpad::execute(QJsonObject{{"type", "scroll"}, {"dx", 30}, {"dy", 50}, {"delta", 80}});

        QCOMPARE(calls_, (QStringList{QStringLiteral("hscroll 0 30"), QStringLiteral("scroll 0 80")}));
    }
};

QTEST_MAIN(TstPhoneboxTrackpad)

#include "tst_phonebox_trackpad.moc"
