

// own
#include <Shortcuts.hpp>

// qt
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxShortcuts : public QObject
{
    Q_OBJECT

private:
    static QJsonObject config(const QJsonArray &shortcuts) { return QJsonObject{{"shortcuts", shortcuts}}; }

private slots:
    void homeIsExpanded()
    {
        QVERIFY(Shortcuts::expandHome("~/x").endsWith("/x"));
        QVERIFY(!Shortcuts::expandHome("~/x").startsWith("~"));
        QVERIFY(!Shortcuts::expandHome("-a ~/x").contains("~"));
        QCOMPARE(Shortcuts::expandHome("a~b"), QStringLiteral("a~b"));
    }

    void unknownShortcutAndLongPress()
    {
        const QJsonObject c = config({QJsonObject{{"id", "a"}, {"label", "A"}, {"cmd", "true"}}});

        QVERIFY(Shortcuts::run(c, "nope").contains("no such shortcut"));
        QVERIFY(Shortcuts::run(c, "a", true).contains("no long press"));
    }

    void runsAProgram()
    {
#if defined(Q_OS_WIN)
        QSKIP("usa sh");
#endif
        QTemporaryDir dir;
        const QString marker = dir.filePath(QStringLiteral("hecho"));
        const QJsonObject c = config({QJsonObject{{"id", "a"}, {"label", "A"}, {"cmd", "sh"}, {"args", QStringLiteral("-c \"touch %1\"").arg(marker)}}});

        QVERIFY(Shortcuts::run(c, "a").isEmpty());
        QTRY_VERIFY(QFile::exists(marker));
    }

    void builtinsAreNotAvailableYet() { QVERIFY(Shortcuts::run(config({QJsonObject{{"id", "m"}, {"label", "M"}, {"cmd", "builtin:cycle"}}}), "m").contains("not available")); }

    void toggleRemembersItsState()
    {
#if defined(Q_OS_WIN)
        QSKIP("usa true");
#endif
        const QJsonObject c = config({QJsonObject{{"id", "t"}, {"label", "T"}, {"cmd", "true"}, {"toggle", true}}});

        QCOMPARE(Shortcuts::states(c).value("t").toBool(), false);
        QVERIFY(Shortcuts::run(c, "t").isEmpty());
        QCOMPARE(Shortcuts::states(c).value("t").toBool(), true);
        QVERIFY(Shortcuts::run(c, "t").isEmpty());
        QCOMPARE(Shortcuts::states(c).value("t").toBool(), false);
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxShortcuts)

#include "tst_phonebox_shortcuts.moc"
