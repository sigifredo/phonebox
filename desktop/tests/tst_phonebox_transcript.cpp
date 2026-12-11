

// own
#include <ClaudeTranscript.hpp>

// qt
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxTranscript : public QObject
{
    Q_OBJECT

private slots:
    void messagesAndSteps()
    {
        const QList<QByteArray> lines = {
            R"J({"type":"user","timestamp":"2026-12-10T10:00:00.000Z","message":{"content":"hola <system-reminder>secreto</system-reminder>"}})J",
            R"J({"type":"assistant","timestamp":"2026-12-10T10:00:01.000Z","message":{"content":[{"type":"text","text":"uno"},{"type":"tool_use","id":"t1","name":"Bash","input":{"command":"cd /x && git status"}}]}})J",
            R"J({"type":"assistant","timestamp":"2026-12-10T10:00:02.000Z","message":{"content":[{"type":"text","text":"dos"}]}})J",
            R"J({"type":"user","message":{"content":[{"type":"tool_result","tool_use_id":"t1"}]}})J",
            R"J({"type":"assistant","isSidechain":true,"message":{"content":[{"type":"text","text":"de un sub-agente"}]}})J",
            R"J({"type":"assistant","message":{"content":[{"type":"tool_use","id":"t2","name":"Read","input":{"file_path":"/home/u/p/a.txt"}}]}})J",
            R"J({"type":"user","message":{"content":"<command-name>/clear</command-name>"}})J",
            "{no es json \"user\""};
        const ClaudeTranscript::View view = ClaudeTranscript::parse(lines);

        QCOMPARE(view.messages.size(), 2);
        QCOMPARE(view.messages[0].text, QStringLiteral("hola"));
        QCOMPARE(view.messages[1].role, QStringLiteral("assistant"));
        QCOMPARE(view.messages[1].text, QStringLiteral("uno\n\ndos"));
        QCOMPARE(view.steps.size(), 2);
        QCOMPARE(view.steps[0].detail, QStringLiteral("git"));
        QVERIFY(!view.steps[0].running);
        QCOMPARE(view.steps[1].detail, QStringLiteral("a.txt"));
        QVERIFY(view.steps[1].running);
    }

    void offAndRunningOnly()
    {
        QTemporaryDir dir;
        const QString claude = dir.filePath(QStringLiteral(".claude"));
        const QString file = claude + QStringLiteral("/projects/-w-p/abcdef12.jsonl");

        QDir().mkpath(QFileInfo(file).absolutePath());

        QFile out(file);

        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write("{\"type\":\"user\",\"message\":{\"content\":\"hola\"}}\n");
        out.close();

        SessionMonitor::Session running;

        running.id = QStringLiteral("claude:abcdef12");
        running.tool = QStringLiteral("claude");

        QVERIFY(!ClaudeTranscript::forPhone(false, {running}, running.id, claude).value(QStringLiteral("enabled")).toBool());
        QCOMPARE(ClaudeTranscript::forPhone(true, {running}, running.id, claude).value(QStringLiteral("messages")).toArray().size(), 1);
        // una sesión que no corre no ofrece su conversación
        QCOMPARE(ClaudeTranscript::forPhone(true, {}, running.id, claude).value(QStringLiteral("messages")).toArray().size(), 0);
        QVERIFY(ClaudeTranscript::findFile(QStringLiteral("../etc"), claude).isEmpty());
    }

    void programNames()
    {
        QCOMPARE(ClaudeTranscript::program(QStringLiteral("git status")), QStringLiteral("git"));
        QCOMPARE(ClaudeTranscript::program(QStringLiteral("FOO=1 /usr/bin/npm test")), QStringLiteral("npm"));
        QCOMPARE(ClaudeTranscript::program(QStringLiteral("cd /tmp && make -j8")), QStringLiteral("make"));
        QCOMPARE(ClaudeTranscript::program(QStringLiteral("sudo ls")), QStringLiteral("ls"));
        QCOMPARE(ClaudeTranscript::program(QStringLiteral("echo $(whoami)")), QString());
        QCOMPARE(ClaudeTranscript::program(QStringLiteral("\"quoted\" arg")), QString());
        QCOMPARE(ClaudeTranscript::program(QStringLiteral("time -f x ls")), QString());
        QCOMPARE(ClaudeTranscript::program(QStringLiteral("echo 'unclosed")), QString());
    }
};

QTEST_MAIN(TstPhoneboxTranscript)

#include "tst_phonebox_transcript.moc"
