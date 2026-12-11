

// own
#include <ConfigStore.hpp>
#include <Dictation.hpp>
#include <KeySender.hpp>

// qt
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxDictation : public QObject
{
    Q_OBJECT

private:
    QStringList keys_;
    QStringList typed_;

    static QString configFile(const QTemporaryDir &dir, bool control, bool enter)
    {
        const QJsonObject widget{{"id", "d"}, {"type", "dictate"}, {"options", QJsonObject{{"control", control}, {"enter", enter}}}};
        const QJsonObject config{{"pages", QJsonArray{QJsonObject{{"id", "p"}, {"enabled", true}, {"widgets", QJsonArray{widget}}}}}};
        QFile file(dir.filePath(QStringLiteral("config.json")));

        file.open(QIODevice::WriteOnly);
        file.write(QJsonDocument(config).toJson());

        return file.fileName();
    }

private slots:
    void cleansTheText()
    {
        QCOMPARE(Dictation::clean(QStringLiteral("  hola\n\tmundo  ")), QStringLiteral("hola mundo"));
        QCOMPARE(Dictation::clean(QString(2000, QLatin1Char('a'))).size(), int(Dictation::MaxChars));
    }

    void cleanup() { KeySender::setSink({}); }

    void init()
    {
        keys_.clear();
        typed_.clear();

        KeySender::setSink(KeySender::Sink{[this](const QList<KeySender::Combo> &combos) {
                                               for (const KeySender::Combo &combo : combos)
                                                   keys_.append(combo.join(QLatin1Char('+')));
                                           },
                                           [this](const QString &text) { typed_.append(text); }});
    }

    void onlyAllowedKeysAndModifiers()
    {
        QCOMPARE(Dictation::combo(QStringLiteral("enter"), QStringLiteral("ctrl,shift")), QStringLiteral("ctrl+shift+enter"));
        QVERIFY(Dictation::combo(QStringLiteral("f5"), {}).isEmpty());
        QVERIFY(Dictation::combo(QStringLiteral("enter"), QStringLiteral("win")).isEmpty());
        QVERIFY(Dictation::combo(QStringLiteral("enter"), QStringLiteral("ctrl,ctrl")).isEmpty());
    }

    void refusesWhenTheSwitchIsOff()
    {
        QTemporaryDir dir;
        ConfigStore store(configFile(dir, false, false));

        QCOMPARE(Dictation::type(store, QStringLiteral("p/d"), QStringLiteral("hola")).status, 403);
        QVERIFY(typed_.isEmpty());
    }

    void typesWithATrailingSpaceOrEnter()
    {
        QTemporaryDir dir;
        ConfigStore store(configFile(dir, true, false));

        QCOMPARE(Dictation::type(store, QStringLiteral("p/d"), QStringLiteral("hola mundo")).status, 200);
        QCOMPARE(typed_, QStringList{QStringLiteral("hola mundo ")});
        QCOMPARE(Dictation::type(store, QStringLiteral("p/otro"), QStringLiteral("x")).status, 403);

        typed_.clear();

        QTemporaryDir other;
        ConfigStore withEnter(configFile(other, true, true));

        QCOMPARE(Dictation::type(withEnter, QStringLiteral("p/d"), QStringLiteral("listo")).status, 200);
        QCOMPARE(typed_, QStringList{QStringLiteral("listo")});
        QCOMPARE(keys_, QStringList{QStringLiteral("enter")});
    }
};

QTEST_MAIN(TstPhoneboxDictation)

#include "tst_phonebox_dictation.moc"
