

// own
#include <ApprovalStore.hpp>
#include <ClaudeHook.hpp>
#include <CodexHook.hpp>
#include <CopilotApprovals.hpp>
#include <CursorHook.hpp>
#include <PiHook.hpp>
#include <PushStore.hpp>

// qt
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxApprovals : public QObject
{
    Q_OBJECT

private:
    static ApprovalStore::Approval card(const QString &id, qint64 life = 60000)
    {
        ApprovalStore::Approval approval;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();

        approval.createdAt = now;
        approval.expiresAt = now + life;
        approval.id = id;
        approval.session = QStringLiteral("s1");
        approval.source = QStringLiteral("Claude Code");
        approval.tool = QStringLiteral("Run a command");

        return approval;
    }

private slots:
    void allowAndDeny()
    {
        PushStore push;
        ApprovalStore store(push);
        QString got = QStringLiteral("none");

        store.ask(card(QStringLiteral("a")), [&got](const QString &answer) { got = answer; });
        QCOMPARE(store.pending(), 1);
        QCOMPARE(store.json().value(QStringLiteral("items")).toArray().size(), 1);
        QVERIFY(!store.decide(QStringLiteral("a"), QStringLiteral("always"), {}, QDateTime::currentMSecsSinceEpoch()));
        QVERIFY(!store.decide(QStringLiteral("a"), QStringLiteral("nope"), {}, QDateTime::currentMSecsSinceEpoch()));
        QVERIFY(store.decide(QStringLiteral("a"), QStringLiteral("deny"), {}, QDateTime::currentMSecsSinceEpoch()));
        QCOMPARE(got, QStringLiteral("deny"));
        QCOMPARE(store.pending(), 0);
        QVERIFY(!store.decide(QStringLiteral("a"), QStringLiteral("allow"), {}, QDateTime::currentMSecsSinceEpoch()));
    }

    void alwaysWaitsForItsCountdown()
    {
        PushStore push;
        ApprovalStore store(push);
        ApprovalStore::Approval approval = card(QStringLiteral("w"));
        const qint64 now = QDateTime::currentMSecsSinceEpoch();

        approval.always = true;
        approval.alwaysNotBefore = now + 5000;
        store.ask(approval, [](const QString &) {});
        QVERIFY(!store.decide(QStringLiteral("w"), QStringLiteral("always"), {}, now));
        QVERIFY(store.decide(QStringLiteral("w"), QStringLiteral("always"), {}, now + 6000));
    }

    void answerableQuestions()
    {
        const auto parse = [](const char *json) { return QJsonDocument::fromJson(json).object(); };
        const auto one = ClaudeHook::answerableQuestion(parse(R"J({"questions":[{"question":"Which?","header":"H","options":[{"label":"A","description":"a"},{"label":"B"}]}]})J"));

        QVERIFY(one.has_value());
        QCOMPARE(one->options.size(), 2);
        QCOMPARE(one->options[0].value, QStringLiteral("A"));
        // dos preguntas, multiselección, opciones repetidas o un campo desconocido: se queda como texto
        QVERIFY(!ClaudeHook::answerableQuestion(parse(R"J({"questions":[{"question":"a","options":[{"label":"A"}]},{"question":"b","options":[{"label":"A"}]}]})J")));
        QVERIFY(!ClaudeHook::answerableQuestion(parse(R"J({"questions":[{"question":"a","multiSelect":true,"options":[{"label":"A"}]}]})J")));
        QVERIFY(!ClaudeHook::answerableQuestion(parse(R"J({"questions":[{"question":"a","options":[{"label":"A"},{"label":"A"}]}]})J")));
        QVERIFY(!ClaudeHook::answerableQuestion(parse(R"J({"questions":[{"question":"a","extra":1,"options":[{"label":"A"}]}]})J")));
    }

    void copilotBridgeLifecycle()
    {
        PushStore push;
        ApprovalStore store(push);
        ClaudeHook::Settings settings;
        CopilotApprovals copilot([&settings] { return settings; }, ClaudeHook::Environment{store, [] { return 0.0; }, [] { return true; }});
        const QString id = QStringLiteral("11111111-2222-3333-4444-555555555555");
        const QByteArray body = "{\"request_id\":\"" + id.toUtf8() + "\",\"tool_name\":\"bash\",\"session_id\":\"s\",\"tool_args\":{\"command\":\"ls\"}}";

        QCOMPARE(copilot.create("{").first, 400);
        QCOMPARE(copilot.create("{\"request_id\":\"nope\",\"tool_name\":\"bash\"}").first, 400);

        const auto created = copilot.create(body);

        QCOMPARE(created.first, 200);
        QCOMPARE(created.second.value(QStringLiteral("status")).toString(), QStringLiteral("pending"));
        QCOMPARE(copilot.create(body).first, 409);
        QCOMPARE(store.pending(), 1);
        QVERIFY(copilot.get(id, QStringLiteral("other")).isEmpty());
        QVERIFY(!copilot.cancel(id, QStringLiteral("other")));
        QVERIFY(copilot.cancel(id, QStringLiteral("s")));
        QCOMPARE(copilot.get(id, QStringLiteral("s")).value(QStringLiteral("reason")).toString(), QStringLiteral("cancelled"));
        // la tarjeta se fue con la solicitud
        QCOMPARE(store.pending(), 0);
    }

    void copilotRequestsMapToClaudeShapes()
    {
        const QJsonObject bash = CopilotApprovals::toPermissionRequest(QStringLiteral("PowerShell"), QJsonDocument::fromJson(R"J({"command":"dir","requestSandboxBypass":true})J").object(), QStringLiteral("/w"), QStringLiteral("s"));

        QCOMPARE(bash.value(QStringLiteral("tool_name")).toString(), QStringLiteral("Bash"));
        QCOMPARE(bash.value(QStringLiteral("tool_input")).toObject().value(QStringLiteral("command")).toString(), QStringLiteral("dir"));
        QVERIFY(bash.value(QStringLiteral("tool_input")).toObject().value(QStringLiteral("description")).toString().startsWith(QStringLiteral("Asks to run outside the sandbox.")));

        const QJsonObject create = CopilotApprovals::toPermissionRequest(QStringLiteral("create"), QJsonDocument::fromJson(R"J({"path":"/a/b","file_text":"x"})J").object(), {}, {});

        QCOMPARE(create.value(QStringLiteral("tool_name")).toString(), QStringLiteral("Write"));
        QCOMPARE(create.value(QStringLiteral("tool_input")).toObject().value(QStringLiteral("file_path")).toString(), QStringLiteral("/a/b"));
        QCOMPARE(CopilotApprovals::toPermissionRequest(QStringLiteral("other"), QJsonObject{{"k", 1}}, {}, {}).value(QStringLiteral("tool_name")).toString(), QStringLiteral("other"));
    }

    void copilotSkipsWithoutAPhone()
    {
        PushStore push;
        ApprovalStore store(push);
        ClaudeHook::Settings settings;
        CopilotApprovals copilot([&settings] { return settings; }, ClaudeHook::Environment{store, [] { return 0.0; }, [] { return false; }});
        const auto created = copilot.create("{\"request_id\":\"11111111-2222-3333-4444-555555555555\",\"tool_name\":\"bash\"}");

        QCOMPARE(created.second.value(QStringLiteral("status")).toString(), QStringLiteral("skipped"));
        QCOMPARE(created.second.value(QStringLiteral("reason")).toString(), QStringLiteral("no_phone"));
    }

    void cursorAndCodexInstall()
    {
        QTemporaryDir dir;
        const QString cursor = dir.filePath(QStringLiteral("hooks.json"));
        const QString codex = dir.filePath(QStringLiteral("codex.json"));

        QCOMPARE(CursorHook::configure(true, 8765, 90, cursor), QString());
        QVERIFY(CursorHook::installed(cursor));
        QCOMPARE(CursorHook::configure(true, 8765, 90, cursor), QString());

        QFile file(cursor);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();

        QCOMPARE(root.value(QStringLiteral("version")).toInt(), 1);
        QCOMPARE(root.value(QStringLiteral("hooks")).toObject().value(QStringLiteral("beforeShellExecution")).toArray().size(), 1);
        QCOMPARE(CursorHook::configure(false, 8765, 90, cursor), QString());
        QVERIFY(!CursorHook::installedAny(cursor));

        QCOMPARE(ClaudeHook::configure(true, 8765, 90, codex, QLatin1String(CodexHook::Endpoint)), QString());
        QVERIFY(ClaudeHook::installed(codex, QLatin1String(CodexHook::Endpoint)));
        // el gancho de Codex no pone los de retirada ni el de respuesta
        QVERIFY(!ClaudeHook::installed(codex));
        QFile codexFile(codex);
        QVERIFY(codexFile.open(QIODevice::ReadOnly));
        QVERIFY(!QJsonDocument::fromJson(codexFile.readAll()).object().value(QStringLiteral("hooks")).toObject().contains(QStringLiteral("Stop")));
    }

    void cursorRequestAndOutput()
    {
        const QJsonObject shell = CursorHook::toPermissionRequest(QJsonDocument::fromJson(R"J({"hook_event_name":"beforeShellExecution","command":"ls","conversation_id":"c1","workspace_roots":["/w/p"]})J").object());

        QCOMPARE(shell.value(QStringLiteral("tool_name")).toString(), QStringLiteral("Bash"));
        QCOMPARE(shell.value(QStringLiteral("cwd")).toString(), QStringLiteral("/w/p"));
        QCOMPARE(shell.value(QStringLiteral("session_id")).toString(), QStringLiteral("c1"));

        const QJsonObject mcp = CursorHook::toPermissionRequest(QJsonDocument::fromJson(R"J({"hook_event_name":"beforeMCPExecution","mcp_server_name":"gh","tool_name":"push","tool_input":{"a":1}})J").object());

        QCOMPARE(mcp.value(QStringLiteral("tool_name")).toString(), QStringLiteral("mcp__gh__push"));
        QCOMPARE(mcp.value(QStringLiteral("tool_input")).toObject().value(QStringLiteral("a")).toInt(), 1);
        QVERIFY(CursorHook::toPermissionRequest(QJsonDocument::fromJson(R"J({"hook_event_name":"other"})J").object()).isEmpty());
        QCOMPARE(CursorHook::output(QStringLiteral("deny")).value(QStringLiteral("permission")).toString(), QStringLiteral("deny"));
        QVERIFY(CursorHook::output({}).isEmpty());
    }

    void expires()
    {
        PushStore push;
        ApprovalStore store(push);
        QString got = QStringLiteral("none");

        store.ask(card(QStringLiteral("a"), 50), [&got](const QString &answer) { got = answer; });
        QTRY_COMPARE_WITH_TIMEOUT(got, QString(), 2000);
        QCOMPARE(store.pending(), 0);
    }

    void hookCard()
    {
        ClaudeHook::Settings settings;
        ApprovalStore::Approval approval;
        const QJsonObject input = QJsonDocument::fromJson(R"J({"tool_name":"Bash","tool_input":{"command":"ls -la"},"cwd":"/home/u/proj/","session_id":"s9"})J").object();

        QVERIFY(ClaudeHook::card(input, settings, approval));
        QCOMPARE(approval.tool, QStringLiteral("Run a command"));
        QCOMPARE(approval.detail, QStringLiteral("ls -la"));
        QCOMPARE(approval.project, QStringLiteral("proj"));
        QVERIFY(approval.highRisk);
        QVERIFY(!ClaudeHook::isHighRisk(QStringLiteral("Read")));
        QVERIFY(ClaudeHook::isHighRisk(QStringLiteral("mcp__x__y")));
        QCOMPARE(ClaudeHook::toolTitle(QStringLiteral("mcp__srv__do")), QStringLiteral("Use srv › do"));
    }

    void hookInstallAndRemove()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("settings.json"));

        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"J({"theme":"dark","hooks":{"PostToolUse":[{"matcher":"Edit","hooks":[{"type":"command","command":"echo mine"}]}]}})J");
        file.close();

        QVERIFY(!ClaudeHook::installed(path));
        QCOMPARE(ClaudeHook::configure(true, 8765, 90, path), QString());
        QVERIFY(ClaudeHook::installed(path));
        // instalar dos veces no duplica
        QCOMPARE(ClaudeHook::configure(true, 8765, 90, path), QString());

        file.open(QIODevice::ReadOnly);
        const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        QCOMPARE(root.value(QStringLiteral("theme")).toString(), QStringLiteral("dark"));
        QCOMPARE(root.value(QStringLiteral("hooks")).toObject().value(QStringLiteral("PermissionRequest")).toArray().size(), 1);
        QCOMPARE(root.value(QStringLiteral("hooks")).toObject().value(QStringLiteral("PostToolUse")).toArray().size(), 2);

        QCOMPARE(ClaudeHook::configure(false, 8765, 90, path), QString());
        QVERIFY(!ClaudeHook::installed(path));
        file.open(QIODevice::ReadOnly);
        const QJsonObject after = QJsonDocument::fromJson(file.readAll()).object();
        QCOMPARE(after.value(QStringLiteral("hooks")).toObject().value(QStringLiteral("PostToolUse")).toArray().size(), 1);
        QVERIFY(!after.value(QStringLiteral("hooks")).toObject().contains(QStringLiteral("PermissionRequest")));
    }

    void piExtension()
    {
        const QString text = PiHook::extensionText(8765, 90, QStringLiteral("Pi"));

        QVERIFY(text.startsWith(QLatin1String(PiHook::Marker)));
        QVERIFY(text.contains(QStringLiteral("http://127.0.0.1:8765/api/hooks/pi/permission")));
        QVERIFY(text.contains(QStringLiteral("const PHONEBOX_TIMEOUT_MS = 95 * 1000;")));
    }

    void questionAcceptsOnlyItsOptions()
    {
        PushStore push;
        ApprovalStore store(push);
        QString got;
        ApprovalStore::Approval approval = card(QStringLiteral("q"));

        approval.kind = QStringLiteral("question");
        approval.options = {{QString(), QStringLiteral("Yes"), QStringLiteral("Yes")}};
        store.ask(approval, [&got](const QString &answer) { got = answer; });

        const qint64 now = QDateTime::currentMSecsSinceEpoch();

        QVERIFY(!store.decide(QStringLiteral("q"), QStringLiteral("allow"), {}, now));
        QVERIFY(!store.decide(QStringLiteral("q"), QStringLiteral("answer"), QStringLiteral("Maybe"), now));
        QVERIFY(store.decide(QStringLiteral("q"), QStringLiteral("answer"), QStringLiteral("Yes"), now));
        QCOMPARE(got, QStringLiteral("Yes"));
    }

    void withdrawFindsItsSession()
    {
        PushStore push;
        ApprovalStore store(push);
        ApprovalStore::Approval other = card(QStringLiteral("o"));

        other.session = QStringLiteral("s2");
        store.ask(card(QStringLiteral("a")), [](const QString &) {});
        store.ask(other, [](const QString &) {});
        QCOMPARE(store.withdraw(QStringLiteral("Claude Code"), QStringLiteral("s1")), 1);
        QCOMPARE(store.pending(), 1);
    }
};

QTEST_MAIN(TstPhoneboxApprovals)

#include "tst_phonebox_approvals.moc"
