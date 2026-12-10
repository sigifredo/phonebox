

// own
#include <PushStore.hpp>
#include <WebhookApi.hpp>

// qt
#include <QJsonArray>
#include <QSignalSpy>
#include <QTemporaryDir>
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

    void valuesAreStoredWithAChainOfVersions()
    {
        PushStore store;
        const qint64 before = store.version();

        QVERIFY(store.set("temp", 21.5).isEmpty());
        QVERIFY(store.version() > before);
        QCOMPARE(store.get("temp").data.toDouble(), 21.5);

        const PushStore::Event event = store.since(0).last();

        QCOMPARE(event.kind, QStringLiteral("push"));
        QCOMPARE(static_cast<qint64>(event.data.toObject().value("baseVersion").toDouble()), before);
        QCOMPARE(static_cast<qint64>(event.data.toObject().value("version").toDouble()), store.version());
        QCOMPARE(event.data.toObject().value("key").toString(), QStringLiteral("temp"));

        QVERIFY(store.remove("temp"));
        QVERIFY(!store.remove("temp"));
        QVERIFY(store.get("temp").data.isUndefined());
    }

    void valuesAreValidated()
    {
        PushStore store;

        QVERIFY(!store.set("mala clave", 1).isEmpty());
        QVERIFY(!store.set(QString(65, QLatin1Char('a')), 1).isEmpty());

        QJsonValue deep = 1;

        for (int i = 0; i < PushStore::MaxDepth + 1; ++i)
            deep = QJsonArray{deep};

        QVERIFY(store.set("deep", deep).contains("nested too deeply"));

        for (int i = 0; i < PushStore::MaxItems; ++i)
            QVERIFY(store.set(QStringLiteral("k%1").arg(i), i).isEmpty());

        QVERIFY(store.set("uno-mas", 1).contains("too many keys"));
        QVERIFY(store.set("k0", 5).isEmpty());
    }

    void valuesExpire()
    {
        PushStore store;

        QVERIFY(store.set("corto", 1, 1).isEmpty());
        QVERIFY(store.set("ttl-en-el-valor", QJsonObject{{"ttl", 1}, {"v", 2}}).isEmpty());
        QVERIFY(!store.get("corto").data.isUndefined());
        QTRY_VERIFY_WITH_TIMEOUT(store.get("corto").data.isUndefined(), 3000);
        QTRY_VERIFY_WITH_TIMEOUT(store.snapshot().isEmpty(), 3000);
        QTRY_VERIFY_WITH_TIMEOUT(store.since(0).last().data.toObject().contains("remove"), 3000);
    }

    void valuesSurviveARestart()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("data.json"));

        {
            PushStore store(path);

            QVERIFY(store.set("clave", QJsonObject{{"a", 1}}).isEmpty());
        }

        PushStore again(path);

        QCOMPARE(again.get("clave").data.toObject().value("a").toInt(), 1);
        QVERIFY(again.get("clave").at > 0);
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxPush)

#include "tst_phonebox_push.moc"
