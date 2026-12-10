

// own
#include <Shortcuts.hpp>
#include <ShortcutValues.hpp>

// qt
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxValues : public QObject
{
    Q_OBJECT

private:
    static QJsonObject program(const QString &args = QStringLiteral("{value}"), double min = 0, double max = 100, double step = 1)
    {
        return QJsonObject{{"id", "v"}, {"cmd", "/bin/sh"}, {"args", args}, {"value", QJsonObject{{"min", min}, {"max", max}, {"step", step}}}};
    }

    QString check(const QJsonObject &shortcut, const QString &raw, QString *text = nullptr)
    {
        QString out;
        const QString error = ShortcutValues::check(shortcut, raw, out);

        if (text)
            *text = out;

        return error;
    }

private slots:
    void aNumberInRangeIsAccepted()
    {
#if defined(Q_OS_WIN)
        QSKIP("usa /bin/sh");
#endif
        QString text;

        QVERIFY(check(program(), "37", &text).isEmpty());
        QCOMPARE(text, QStringLiteral("37"));
        QVERIFY(check(program(), "0").isEmpty());
        QVERIFY(check(program(), "100").isEmpty());
        QVERIFY(check(program("{value}", -10, 10, 0.5), "-2.5", &text).isEmpty());
        QCOMPARE(text, QStringLiteral("-2.5"));
        QVERIFY(check(program("{value}", 0, 10, 0.5), "3.50", &text).isEmpty());
        QCOMPARE(text, QStringLiteral("3.5"));
        QVERIFY(check(program(), "-0", &text).isEmpty());
        QCOMPARE(text, QStringLiteral("0"));
    }

    void onlyAPlainNumberPasses()
    {
#if defined(Q_OS_WIN)
        QSKIP("usa /bin/sh");
#endif
        for (const char *bad : {"", "abc", "1e2", "+5", " 5", "5 ", "5; rm -rf", "$(id)", "1,5", "NaN", "Infinity", "0x10", ".5", "5.", "--5", "1 2", "1\n2", "1234567890123456"})
            QVERIFY2(check(program(), bad).contains("plain number"), bad);
    }

    void outOfRangeAndOffStep()
    {
#if defined(Q_OS_WIN)
        QSKIP("usa /bin/sh");
#endif
        QCOMPARE(check(program(), "101"), QStringLiteral("The value must be from 0 to 100."));
        QCOMPARE(check(program(), "-1"), QStringLiteral("The value must be from 0 to 100."));
        QCOMPARE(check(program("{value}", 0, 10, 2), "3"), QStringLiteral("The value must be 0 plus a multiple of 2."));
        QVERIFY(check(program("{value}", 0, 10, 2), "4").isEmpty());
        QVERIFY(check(program("{value}", 0, 1, 0.1), "0.3").isEmpty());
        QVERIFY(check(program("{value}", 0, 1, 0.1), "0.35").contains("multiple of"));
        QVERIFY(check(program(), "1.0000001").contains("multiple of"));
        // El rango invertido se ordena.
        QVERIFY(check(program("{value}", 10, 0), "5").isEmpty());
    }

    void onlyProgramsAndAddressesTakeAValue()
    {
        QJsonObject noRange = program();

        noRange.remove("value");
        QVERIFY(check(noRange, "5").contains("takes no value"));

        QJsonObject toggle = program();

        toggle["toggle"] = true;
        QVERIFY(check(toggle, "5").contains("takes no value"));

        QJsonObject builtin = program();

        builtin["cmd"] = "builtin:keys";
        QVERIFY(check(builtin, "5").contains("takes no value"));

        QJsonObject missing = program();

        missing["cmd"] = "no-existe-este-programa";
        QVERIFY(check(missing, "5").contains("program found on this computer"));

        QJsonObject address = program();

        address["cmd"] = "https://example.com/set?v={value}";
        QVERIFY(check(address, "5").isEmpty());
        address["cmd"] = "https://example.com/set";
        QVERIFY(check(address, "5").contains("Put {value} in the address"));

        QJsonObject named = program();

        named["cmd"] = "/bin/{value}";
        QVERIFY(check(named, "5").contains("program found on this computer"));
    }

    void placeholderMustBeAnArgumentOfItsOwn()
    {
        QVERIFY(!ShortcutValues::embedded("--level {value}"));
        QVERIFY(!ShortcutValues::embedded("{value}"));
        QVERIFY(!ShortcutValues::embedded("a\t{value}\tb"));
        QVERIFY(ShortcutValues::embedded("--seek={value}"));
        QVERIFY(ShortcutValues::embedded("{value}s"));
        QVERIFY(ShortcutValues::embedded("\"{value}\""));
        QVERIFY(ShortcutValues::embedded("--title \"at {value}\""));
        QVERIFY(!ShortcutValues::embedded("--title \"a b\" {value}"));
        QVERIFY(ShortcutValues::openQuote("a \"b {value"));
        QVERIFY(!ShortcutValues::openQuote("a \"b\" {value}"));
        QVERIFY(!ShortcutValues::openQuote("a \\\"b {value}"));

        QVERIFY(check(program("--seek={value}"), "5").contains("unquoted argument of its own"));
        QVERIFY(check(program("\"a {value}"), "5").contains("embedded") || check(program("\"a {value}"), "5").contains("unquoted") || check(program("\"a {value}"), "5").contains("quote"));
    }

    void argumentsAreSplitLikeWindows()
    {
        QCOMPARE(ShortcutValues::arguments("-c {value}", "37"), (QStringList{"-c", "37"}));
        QCOMPARE(ShortcutValues::arguments("{value} --x", "5"), (QStringList{"5", "--x"}));
        QCOMPARE(ShortcutValues::arguments("--x", "5"), (QStringList{"--x", "5"}));
        QCOMPARE(ShortcutValues::arguments("--x {value}", QString()), (QStringList{"--x"}));
        QCOMPARE(ShortcutValues::arguments("--t \"a b\" {value}", "9"), (QStringList{"--t", "a b", "9"}));
        QCOMPARE(ShortcutValues::arguments("\"say \"\"hi\"\"\" {value}", "9"), (QStringList{"say \"hi\"", "9"}));
        QCOMPARE(ShortcutValues::arguments("a\\\\\"b c\" {value}", "9"), (QStringList{"a\\b c", "9"}));
        // Un marcador entrecomillado se rechaza: la lista queda vacía.
        QVERIFY(ShortcutValues::arguments("\"{value}\"", "9").isEmpty());
        QCOMPARE(ShortcutValues::withoutPlaceholder("a {value} b"), QStringLiteral("a  b"));
        QCOMPARE(ShortcutValues::withoutPlaceholder("{value}"), QString());
    }

    void thePhoneNeverControlsTheCommandLine()
    {
#if defined(Q_OS_WIN)
        QSKIP("usa sh");
#endif
        QTemporaryDir dir;
        const QString out = dir.filePath("out.txt");
        const QJsonObject shortcut{{"id", "v"}, {"cmd", "/bin/sh"}, {"args", QStringLiteral("-c \"printf '%s|' \\\"$0\\\" \\\"$@\\\" > %1\" {value}").arg(out)}, {"value", QJsonObject{{"min", 0}, {"max", 100}, {"step", 1}}}};
        QString text;

        QVERIFY(ShortcutValues::check(shortcut, "42", text).isEmpty());
        QVERIFY(Shortcuts::run(QJsonObject{{"shortcuts", QJsonArray{shortcut}}}, "v", false, text).isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(out), 3000);
        QTest::qWait(100);

        QFile file(out);

        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(file.readAll()), QStringLiteral("42|"));
    }

    void rateGate()
    {
        for (int i = 0; i < ShortcutValues::PerSecond; ++i)
            QVERIFY(ShortcutValues::tryTake("rate", 10000 + i));

        QVERIFY(!ShortcutValues::tryTake("rate", 10500));
        QVERIFY(ShortcutValues::tryTake("other", 10500));
        // Pasado un segundo desde cada uso, vuelve a haber lugar.
        QVERIFY(ShortcutValues::tryTake("rate", 11004));
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxValues)

#include "tst_phonebox_values.moc"
