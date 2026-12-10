

// own
#include <KeySender.hpp>
#include <Shortcuts.hpp>

// qt
#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

class TstPhoneboxKeys : public QObject
{
    Q_OBJECT

private:
    QList<KeySender::Combo> keys_;
    QStringList typed_;

    void cleanup() { KeySender::setSink({}); }
    static QJsonObject config(const QJsonArray &shortcuts) { return QJsonObject{{"shortcuts", shortcuts}}; }

    void install()
    {
        keys_.clear();
        typed_.clear();

        KeySender::Sink sink;

        sink.keys = [this](const QList<KeySender::Combo> &combos) { keys_.append(combos); };
        sink.text = [this](const QString &text) { typed_.append(text); };
        KeySender::setSink(sink);
    }

private slots:
    void keysAndTextShortcuts()
    {
        install();

        const QJsonObject c = config({QJsonObject{{"id", "k"}, {"cmd", "builtin:keys"}, {"args", "ctrl+shift+t"}}, QJsonObject{{"id", "t"}, {"cmd", "builtin:text"}, {"args", "hola mundo"}}, QJsonObject{{"id", "bad"}, {"cmd", "builtin:keys"}, {"args", "ctrl+nope"}}});

        QVERIFY(Shortcuts::run(c, "k").isEmpty());
        QCOMPARE(keys_.size(), 1);
        QCOMPARE(keys_[0], (KeySender::Combo{"ctrl", "shift", "t"}));
        QVERIFY(Shortcuts::run(c, "t").isEmpty());
        QCOMPARE(typed_, (QStringList{"hola mundo"}));
        QVERIFY(Shortcuts::run(c, "bad").contains("unknown key"));
    }

    void macroRunsItsStepsInOrder()
    {
        install();

        const QJsonObject c = config({
            QJsonObject{{"id", "m"}, {"cmd", "builtin:macro"}, {"steps", QJsonArray{"keys:ctrl+a", "text:hola", "wait:10", "shortcut:k", "win+d"}}},
            QJsonObject{{"id", "k"}, {"cmd", "builtin:keys"}, {"args", "f5"}},
        });

        QVERIFY(Shortcuts::run(c, "m").isEmpty());
        QCOMPARE(keys_.size(), 3);
        QCOMPARE(keys_[0], (KeySender::Combo{"ctrl", "a"}));
        QCOMPARE(keys_[1], (KeySender::Combo{"f5"}));
        QCOMPARE(keys_[2], (KeySender::Combo{"win", "d"}));
        QCOMPARE(typed_, (QStringList{"hola"}));
    }

    void macrosThatCallEachOtherStop()
    {
        install();

        const QJsonObject c = config({QJsonObject{{"id", "a"}, {"cmd", "builtin:macro"}, {"steps", QJsonArray{"shortcut:b"}}}, QJsonObject{{"id", "b"}, {"cmd", "builtin:macro"}, {"steps", QJsonArray{"shortcut:a"}}}});

        QVERIFY(Shortcuts::run(c, "a").contains("too deeply"));
    }

    void macroStopsAtTheFirstFailure()
    {
        install();

        const QJsonObject c = config({QJsonObject{{"id", "m"}, {"cmd", "builtin:macro"}, {"steps", QJsonArray{"keys:a", "shortcut:nope", "keys:b"}}}});

        QVERIFY(Shortcuts::run(c, "m").contains("no such shortcut"));
        QCOMPARE(keys_.size(), 1);
        QVERIFY(Shortcuts::run(config({QJsonObject{{"id", "m"}, {"cmd", "builtin:macro"}, {"steps", QJsonArray{"mystery:1"}}}}), "m").contains("unknown macro step"));
        QVERIFY(Shortcuts::run(config({QJsonObject{{"id", "m"}, {"cmd", "builtin:macro"}, {"steps", QJsonArray{"if:something"}}}}), "m").contains("not available"));
    }

    void muteSendsTheMuteKey()
    {
        install();

        QVERIFY(Shortcuts::run(config({QJsonObject{{"id", "m"}, {"cmd", "builtin:mute"}}}), "m").isEmpty());
        QCOMPARE(keys_[0], (KeySender::Combo{"mute"}));
    }

    void normalizesNames()
    {
        QCOMPARE(KeySender::normalize("Control"), QStringLiteral("ctrl"));
        QCOMPARE(KeySender::normalize("cmd"), QStringLiteral("win"));
        QCOMPARE(KeySender::normalize("Option"), QStringLiteral("alt"));
        QCOMPARE(KeySender::normalize("Return"), QStringLiteral("enter"));
        QCOMPARE(KeySender::normalize("Esc"), QStringLiteral("esc"));
        QCOMPARE(KeySender::normalize("PgDn"), QStringLiteral("pagedown"));
        QCOMPARE(KeySender::normalize("Play/Pause"), QStringLiteral("playpause"));
        QCOMPARE(KeySender::normalize("VolUp"), QStringLiteral("volumeup"));
        QCOMPARE(KeySender::normalize("KP_3"), QStringLiteral("numpad3"));
        QCOMPARE(KeySender::normalize("num3"), QStringLiteral("numpad3"));
        QCOMPARE(KeySender::normalize("numpad_add"), QStringLiteral("numpadadd"));
        QCOMPARE(KeySender::normalize("kpplus"), QStringLiteral("numpadadd"));
        QCOMPARE(KeySender::normalize("numpad/"), QStringLiteral("numpaddivide"));
    }

    void parsesCombos()
    {
        QString error;
        const QList<KeySender::Combo> combos = KeySender::parse("Ctrl+Shift+M, Win+D", error);

        QVERIFY(error.isEmpty());
        QCOMPARE(combos.size(), 2);
        QCOMPARE(combos[0], (KeySender::Combo{"ctrl", "shift", "m"}));
        QCOMPARE(combos[1], (KeySender::Combo{"win", "d"}));
        QCOMPARE(KeySender::parse("f13", error).first(), (KeySender::Combo{"f13"}));
        QCOMPARE(KeySender::parse("ctrl+alt+delete", error).first(), (KeySender::Combo{"ctrl", "alt", "delete"}));
    }

    void refusesWhatIsNotAKey()
    {
        QString error;

        KeySender::parse("", error);
        QCOMPARE(error, QStringLiteral("no keys given"));
        KeySender::parse("ctrl+a+b", error);
        QVERIFY(error.contains("more than one key"));
        KeySender::parse("ctrl+banana", error);
        QVERIFY(error.contains("unknown key"));
        KeySender::parse("f25", error);
        QVERIFY(error.contains("unknown key"));
        KeySender::parse("f0", error);
        QVERIFY(error.contains("unknown key"));
    }

    void tablesAgree()
    {
        QCOMPARE(KeySender::windowsVk("ctrl"), 0xA2);
        QCOMPARE(KeySender::windowsVk("a"), 'A');
        QCOMPARE(KeySender::windowsVk("f5"), 0x74);
        QCOMPARE(KeySender::windowsVk("numpad3"), 0x63);
        QCOMPARE(KeySender::xdotoolName("win"), QStringLiteral("super"));
        QCOMPARE(KeySender::xdotoolName("enter"), QStringLiteral("Return"));
        QCOMPARE(KeySender::xdotoolName("f5"), QStringLiteral("F5"));
        QCOMPARE(KeySender::xdotoolName("numpad3"), QStringLiteral("KP_3"));
        QCOMPARE(KeySender::macCode("enter"), 36);
        QCOMPARE(KeySender::macCode("playpause"), -1);
    }
};

QTEST_MAIN(TstPhoneboxKeys)

#include "tst_phonebox_keys.moc"
