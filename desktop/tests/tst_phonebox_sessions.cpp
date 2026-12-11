

// own
#include <SessionMonitor.hpp>

// qt
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxSessions : public QObject
{
    Q_OBJECT

private:
    static void write(const QString &path, const QByteArray &data)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());

        QFile file(path);

        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(data);
    }

private slots:
    void claudeSessions()
    {
        QTemporaryDir dir;
        SessionMonitor::Sources sources;

        sources.claudeDir = dir.filePath(QStringLiteral(".claude"));
        sources.codexDir = dir.filePath(QStringLiteral("none"));
        sources.alive = [](qint64 pid, const QString &) { return pid == 100; };

        write(sources.claudeDir + QStringLiteral("/sessions/a.json"), R"J({"pid":100,"sessionId":"s1","cwd":"/w/proj","name":"mi-chat","nameSource":"user","status":"busy","statusUpdatedAt":5,"startedAt":4})J");
        write(sources.claudeDir + QStringLiteral("/sessions/b.json"), R"J({"pid":200,"sessionId":"s2","cwd":"/w/other"})J");
        write(sources.claudeDir + QStringLiteral("/sessions/c.json"), R"J({"pid":100,"sessionId":"s3","cwd":"/home/u/.claude-mem/observer-sessions/1"})J");

        const QList<SessionMonitor::Session> rows = SessionMonitor::readClaude(sources, true);

        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows[0].id, QStringLiteral("claude:s1"));
        QCOMPARE(rows[0].project, QStringLiteral("proj"));
        QCOMPARE(rows[0].status, QStringLiteral("busy"));
        QCOMPARE(rows[0].since, qint64(5));
        QCOMPARE(rows[0].title.value_or(QString()), QStringLiteral("mi-chat"));
        QVERIFY(!SessionMonitor::readClaude(sources, false)[0].title.has_value());
    }

    void claudeTitleComesFromTheTranscript()
    {
        QTemporaryDir dir;
        const QString claude = dir.filePath(QStringLiteral(".claude"));

        write(claude + QStringLiteral("/projects/-w-proj/s1.jsonl"), "{\"type\":\"ai-title\",\"aiTitle\":\"Primero\"}\n{\"type\":\"user\"}\n{\"type\":\"custom-title\",\"customTitle\":\"Mío\"}\n");
        QCOMPARE(SessionMonitor::claudeTitle(claude, QStringLiteral("/w/proj"), QStringLiteral("s1")), QStringLiteral("Mío"));
        QCOMPARE(SessionMonitor::claudeTitle(claude, QStringLiteral("/w/proj"), QStringLiteral("nope")), QString());
    }

    void codexSessions()
    {
        QTemporaryDir dir;
        SessionMonitor::Sources sources;

        sources.codexDir = dir.filePath(QStringLiteral("sessions"));

        const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
        const QByteArray text = "{\"type\":\"session_meta\",\"payload\":{\"cwd\":\"/w/proj\"}}\n"
                                "{\"type\":\"turn_context\",\"payload\":{\"model\":\"gpt-x\",\"effort\":\"high\"}}\n"
                                "{\"timestamp\":\"" + now.toUtf8() + "\",\"type\":\"event_msg\",\"payload\":{\"type\":\"task_started\",\"turn_id\":\"t1\"}}\n"
                                "{\"type\":\"event_msg\",\"payload\":{\"type\":\"token_count\",\"info\":{\"total_token_usage\":{\"total_tokens\":42},\"model_context_window\":1000}}}\n";

        write(sources.codexDir + QStringLiteral("/2026/12/10/rollout-2026-12-10T10-00-00-abcdef12.jsonl"), text);
        write(sources.codexDir + QStringLiteral("/2026/12/10/rollout-2026-12-10T10-00-01-review000.jsonl"), "{\"type\":\"session_meta\",\"payload\":{\"cwd\":\"/w/x\",\"thread_source\":\"guardian_review\"}}\n");

        SessionMonitor monitor([] { return QJsonObject(); });
        const QList<SessionMonitor::Session> rows = monitor.readCodex(sources);

        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows[0].tool, QStringLiteral("codex"));
        QCOMPARE(rows[0].project, QStringLiteral("proj"));
        QCOMPARE(rows[0].status, QStringLiteral("busy"));
        QCOMPARE(rows[0].model.value_or(QString()), QStringLiteral("gpt-x"));
        QCOMPARE(rows[0].totalTokens.value_or(0), qint64(42));
        QCOMPARE(rows[0].contextWindow.value_or(0), qint64(1000));
    }

    void workFeedShape()
    {
        SessionMonitor monitor([] { return QJsonObject(); });

        monitor.setSessions({});

        const QJsonObject work = monitor.workJson(true, QJsonObject());

        QVERIFY(work.value(QStringLiteral("sessions")).isArray());
        QVERIFY(work.value(QStringLiteral("workbuddy")).toObject().value(QStringLiteral("installed")).toBool());
        QVERIFY(work.contains(QStringLiteral("progress")));
    }
};

QTEST_MAIN(TstPhoneboxSessions)

#include "tst_phonebox_sessions.moc"
