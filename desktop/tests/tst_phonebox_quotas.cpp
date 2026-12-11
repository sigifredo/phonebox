

// own
#include <QuotaMonitor.hpp>

// qt
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxQuotas : public QObject
{
    Q_OBJECT

private:
    static QJsonObject parse(const char *json) { return QJsonDocument::fromJson(json).object(); }

private slots:
    void claudeReplyFeedsTheSnapshot()
    {
        QTemporaryDir dir;
        QuotaMonitor monitor({dir.filePath(QStringLiteral("cache.json")), dir.filePath(QStringLiteral("none.json")), dir.filePath(QStringLiteral("none"))});

        QVERIFY(!monitor.applyClaudeReply(QStringLiteral("Pro"), parse(R"J({"x":1})J"), 1000));
        QVERIFY(monitor.applyClaudeReply(QStringLiteral("Pro"), parse(R"J({"five_hour":{"utilization":12}})J"), 1000));

        const QJsonArray snapshot = monitor.snapshot(2000);

        QCOMPARE(snapshot.size(), 1);
        QCOMPARE(snapshot[0].toObject().value(QStringLiteral("id")).toString(), QStringLiteral("claude"));
        QCOMPARE(snapshot[0].toObject().value(QStringLiteral("limits")).toArray()[0].toObject().value(QStringLiteral("percent")).toDouble(), 12.0);
        // y la lectura sobrevive a un reinicio por el caché
        QuotaMonitor again({dir.filePath(QStringLiteral("cache.json")), dir.filePath(QStringLiteral("none.json")), dir.filePath(QStringLiteral("none"))});

        // la lectura tiene mil milisegundos de edad (1970): vence por antigua y no se carga
        QCOMPARE(again.snapshot(QDateTime::currentMSecsSinceEpoch()).size(), 0);
    }

    void codexReadsItsRateLimits()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("sessions/2026/12/10/rollout-x.jsonl"));

        QDir().mkpath(QFileInfo(file).absolutePath());

        QFile out(file);

        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write("{\"type\":\"turn_context\",\"payload\":{\"model\":\"gpt-x\",\"effort\":\"high\"}}\n"
                  "{\"type\":\"event_msg\",\"payload\":{\"type\":\"token_count\",\"info\":{\"total_token_usage\":{\"total_tokens\":99},\"model_context_window\":500},\"rate_limits\":{\"plan_type\":\"plus\",\"primary\":{\"used_percent\":96,\"window_minutes\":300,\"resets_at\":1800000000},\"secondary\":{\"used_percent\":10,\"window_minutes\":10080,\"resets_at\":1800500000}}}}\n");
        out.close();

        QuotaMonitor monitor({dir.filePath(QStringLiteral("c.json")), dir.filePath(QStringLiteral("none")), dir.filePath(QStringLiteral("sessions"))});
        const std::optional<QuotaMonitor::Provider> codex = monitor.readCodex();

        QVERIFY(codex.has_value());
        QCOMPARE(codex->plan, QStringLiteral("Plus"));
        QCOMPARE(codex->limits.size(), 2);
        QCOMPARE(codex->limits[0].label, QStringLiteral("5-hour"));
        QCOMPARE(codex->limits[0].severity, QStringLiteral("critical"));
        QCOMPARE(codex->limits[0].resetsAt.value_or(0), qint64(1800000000000));
        QCOMPARE(codex->limits[1].label, QStringLiteral("Weekly"));
        QCOMPARE(codex->codex->model, QStringLiteral("gpt-x"));
        QCOMPARE(codex->codex->totalTokens.value_or(0), qint64(99));
    }

    void delays()
    {
        QCOMPARE(QuotaMonitor::claudeDelayMs(true, 0, -1), qint64(180000));
        QCOMPARE(QuotaMonitor::claudeDelayMs(false, 1, -1), qint64(60000));
        QCOMPARE(QuotaMonitor::claudeDelayMs(false, 3, -1), qint64(240000));
        QCOMPARE(QuotaMonitor::claudeDelayMs(false, 20, -1), qint64(900000));
        // Retry-After manda cuando es mayor que el retroceso
        QCOMPARE(QuotaMonitor::claudeDelayMs(false, 1, 600000), qint64(605000));
    }

    void expiredLimitsReadAsReset()
    {
        QuotaMonitor::Provider provider;
        QuotaMonitor::Limit past;
        QuotaMonitor::Limit future;

        past.percent = 100;
        past.resetsAt = 1000;
        future.percent = 30;
        future.resetsAt = 9999999;
        provider.extra = QStringLiteral("Limit reached");
        provider.limits = {past, future};

        const QuotaMonitor::Provider rolled = QuotaMonitor::rolled(provider, 5000);

        QCOMPARE(rolled.limits[0].percent, 0.0);
        QVERIFY(!rolled.limits[0].resetsAt.has_value());
        QCOMPARE(rolled.limits[1].percent, 30.0);
        QCOMPARE(rolled.extra, QString());
    }

    void legacyAndSpendFormats()
    {
        const QList<QuotaMonitor::Limit> legacy = QuotaMonitor::claudeLimits(parse(R"J({"five_hour":{"utilization":5},"seven_day":{"utilization":70}})J"));

        QCOMPARE(legacy.size(), 2);
        QCOMPARE(legacy[1].label, QStringLiteral("Weekly"));
        QCOMPARE(legacy[1].percent, 70.0);

        const QList<QuotaMonitor::Limit> spend = QuotaMonitor::claudeLimits(parse(R"J({"spend":{"used":{"amount_minor":2500,"currency":"USD"},"limit":{"amount_minor":10000,"currency":"USD"}}})J"));

        QCOMPARE(spend.size(), 1);
        QCOMPARE(spend[0].percent, 25.0);
        QCOMPARE(spend[0].resetDescription, QStringLiteral("$25.00 / $100.00"));
        QVERIFY(QuotaMonitor::claudeLimits(parse(R"J({"hello":1})J")).isEmpty());
    }

    void newFormat()
    {
        const QList<QuotaMonitor::Limit> limits = QuotaMonitor::claudeLimits(parse(R"J({"limits":[{"kind":"session","percent":42,"resets_at":"2026-12-10T20:00:00Z","severity":"warning"},{"kind":"weekly_scoped","percent":10,"scope":{"model":{"display_name":"Opus"}}}]})J"));

        QCOMPARE(limits.size(), 2);
        QCOMPARE(limits[0].label, QStringLiteral("5-hour session"));
        QCOMPARE(limits[0].percent, 42.0);
        QCOMPARE(limits[0].severity, QStringLiteral("warning"));
        QCOMPARE(limits[0].windowSec.value_or(0), qint64(18000));
        QVERIFY(limits[0].resetsAt.has_value());
        QCOMPARE(limits[1].label, QStringLiteral("Weekly · Opus"));
    }

    void plansAndExtras()
    {
        QCOMPARE(QuotaMonitor::claudePlan(QStringLiteral("max"), QStringLiteral("default_claude_max_5x")), QStringLiteral("Max · Max 5x"));
        QCOMPARE(QuotaMonitor::claudePlan(QStringLiteral("pro"), {}), QStringLiteral("Pro"));
        QCOMPARE(QuotaMonitor::claudePlan({}, {}), QStringLiteral("Claude"));
        QCOMPARE(QuotaMonitor::claudeExtra(parse(R"J({"extra_usage":{"is_enabled":true,"spend_limit_reached":true,"utilization":50}})J")), QStringLiteral("Limit reached · Extra usage on · 50%"));
        QCOMPARE(QuotaMonitor::claudeExtra(parse(R"J({})J")), QString());
    }
};

QTEST_MAIN(TstPhoneboxQuotas)

#include "tst_phonebox_quotas.moc"
