

// own
#include <ApprovalStore.hpp>
#include <ClaudeHook.hpp>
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
        const QJsonObject input = QJsonDocument::fromJson(R"({"tool_name":"Bash","tool_input":{"command":"ls -la"},"cwd":"/home/u/proj/","session_id":"s9"})").object();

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
        file.write(R"({"theme":"dark","hooks":{"PostToolUse":[{"matcher":"Edit","hooks":[{"type":"command","command":"echo mine"}]}]}})");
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
