

// own
#include <LlamaSwapMonitor.hpp>

// qt
#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

class TstPhoneboxLlamaSwap : public QObject
{
    Q_OBJECT

private:
    static QJsonObject parse(const char *json) { return QJsonDocument::fromJson(json).object(); }

private slots:
    void activityAddsUpTodaysRows()
    {
        const QDateTime day(QDate::currentDate(), QTime(0, 0));
        const QString today = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
        const QJsonObject page = QJsonDocument::fromJson(("{\"total\":2,\"data\":[{\"id\":2,\"timestamp\":\"" + today + "\",\"tokens\":{\"input_tokens\":10,\"output_tokens\":20,\"tokens_per_second\":12.5}},{\"id\":1,\"timestamp\":\"" + today + "\",\"tokens\":{\"input_tokens\":1,\"output_tokens\":2}}]}").toUtf8()).object();
        const auto [activity, complete] = LlamaSwapMonitor::activityFrom({page}, day);

        QVERIFY(complete);
        QCOMPARE(activity.requests.value_or(-1), 2);
        QCOMPARE(activity.inputTokens.value_or(-1), qint64(11));
        QCOMPARE(activity.outputTokens.value_or(-1), qint64(22));
        QCOMPARE(activity.tps.value_or(0), 12.5);
        QVERIFY(activity.lastRequestAt.isValid());
    }

    void incompleteWalkLeavesTokenSumsUnknown()
    {
        const QDateTime day(QDate::currentDate(), QTime(0, 0));
        const QJsonObject page = parse(R"J({"total":5,"data":[{"id":5,"tokens":{"input_tokens":1}}]})J");
        const auto [activity, complete] = LlamaSwapMonitor::activityFrom({page}, day);

        QVERIFY(!complete);
        QVERIFY(!activity.inputTokens.has_value());
        // el total que dice el servidor sí se muestra
        QCOMPARE(activity.requests.value_or(-1), 5);
    }

    void inflightEvents()
    {
        LlamaSwapMonitor monitor([] { return QJsonObject(); });

        monitor.applyInflightEvent(R"J({"operation":"snapshot","requests":[{"id":"a","model":"m","elapsed_ms":100},{"id":7,"model":"n","elapsed_ms":5}]})J");
        QCOMPARE(monitor.inflight().size(), 2);
        // una instantánea sin lista conserva la viva
        monitor.applyInflightEvent(R"J({"operation":"snapshot"})J");
        QCOMPARE(monitor.inflight().size(), 2);
        monitor.applyInflightEvent(R"J({"operation":"upsert","request":{"id":"a","model":"m2","elapsed_ms":200}})J");
        QCOMPARE(monitor.inflight().size(), 2);
        monitor.applyInflightEvent(R"J({"operation":"remove","id":7})J");
        QCOMPARE(monitor.inflight().size(), 1);
        // una entrada mal formada se descarta, no la lista
        monitor.applyInflightEvent(R"J({"operation":"upsert","request":{"id":"b","elapsed_ms":"x"}})J");
        QCOMPARE(monitor.inflight().size(), 1);
        monitor.applyInflightEvent(R"J({"operation":"snapshot","requests":[]})J");
        QCOMPARE(monitor.inflight().size(), 0);
    }

    void loadedModels()
    {
        const QStringList models = LlamaSwapMonitor::loadedModels(parse(R"J({"data":[{"id":"a","status":{"value":"loaded"}},{"id":"b","status":{"value":"unloaded"}},{"id":"c"}]})J"));

        QCOMPARE(models, QStringList{QStringLiteral("a")});
    }

    void phoneNeverSeesPathsOrBytes()
    {
        LlamaSwapMonitor monitor([] { return QJsonObject{{"llamaSwap", QJsonObject{{"url", "http://127.0.0.1:1/"}}}}; });

        monitor.applyInflightEvent(R"J({"operation":"snapshot","requests":[{"id":"a","model":"m","req_path":"/secret","resp_bytes":42}]})J");

        const QByteArray text = QJsonDocument(monitor.json()).toJson();

        QVERIFY(!text.contains("secret"));
        QVERIFY(!text.contains("resp_bytes"));
    }
};

QTEST_MAIN(TstPhoneboxLlamaSwap)

#include "tst_phonebox_llamaswap.moc"
