

// own
#include <PushStore.hpp>

// qt
#include <QJsonArray>
#include <QSignalSpy>
#include <QTest>

class TstPhoneboxPush : public QObject
{
    Q_OBJECT

private slots:
    void deviceIdsKeepOnlyPlausibleOnes()
    {
        const QStringList ids = PushStore::deviceIds({"abc123", "abc123", "", "no valido!", QString(40, QLatin1Char('a'))});

        QCOMPARE(ids, QStringList{"abc123"});
    }

    void eventsAreNumberedAndFiltered()
    {
        PushStore store;
        QSignalSpy spy(&store, &PushStore::emitted);

        store.publish(QStringLiteral("notify"));
        store.publish(QStringLiteral("refresh"));

        QCOMPARE(spy.count(), 2);
        QCOMPARE(store.seq(), 2);
        QCOMPARE(store.since(1).size(), 1);
        QCOMPARE(store.since(1).first().kind, QStringLiteral("refresh"));
    }

    void gotoWithDevicesOnlyReachesThem()
    {
        PushStore store;
        const auto event = store.publish(QStringLiteral("goto"), QJsonObject{{"devices", QJsonArray{"a1"}}});

        QVERIFY(PushStore::reaches(event, QStringLiteral("a1")));
        QVERIFY(!PushStore::reaches(event, QStringLiteral("b2")));
        QVERIFY(!PushStore::reaches(event, QString()));
        QVERIFY(PushStore::reaches(store.publish(QStringLiteral("notify")), QStringLiteral("b2")));
    }

    void queueKeepsTheNewest()
    {
        PushStore store;

        for (int i = 0; i < PushStore::MaxEvents + 5; ++i)
            store.publish(QStringLiteral("notify"));

        QCOMPARE(store.since(0).size(), PushStore::MaxEvents);
        QCOMPARE(store.since(0).last().seq, PushStore::MaxEvents + 5);
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxPush)

#include "tst_phonebox_push.moc"
