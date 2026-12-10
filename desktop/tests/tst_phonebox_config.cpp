

// own
#include <ConfigStore.hpp>
#include <LooseJson.hpp>

// qt
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxConfig : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir dir_;

    QString write(const QByteArray &text)
    {
        const QString path = dir_.filePath(QStringLiteral("config.json"));
        QFile file(path);

        file.open(QIODevice::WriteOnly | QIODevice::Truncate);
        file.write(text);

        return path;
    }

private slots:
    void looseJsonKeepsCommentMarkersInsideStrings()
    {
        const QJsonDocument doc = LooseJson::parse("{\"url\": \"http://x/*y*/\"} // fin");

        QCOMPARE(doc.object().value("url").toString(), QStringLiteral("http://x/*y*/"));
    }

    void looseJsonReadsCommentsAndTrailingCommas()
    {
        QJsonParseError error;
        const QJsonDocument doc = LooseJson::parse("\xEF\xBB\xBF{\n// nota\n\"a\": [1, 2,], /* otra */ \"b\": true,\n}", &error);

        QCOMPARE(error.error, QJsonParseError::NoError);
        QCOMPARE(doc.object().value("a").toArray().size(), 2);
        QVERIFY(doc.object().value("b").toBool());
    }

    void newFileHasDefaultPagesAndTokens()
    {
        ConfigStore store(dir_.filePath(QStringLiteral("none.json")));
        const QJsonObject c = store.get();

        QCOMPARE(c.value("pages").toArray().size(), ConfigStore::DefaultPages.size());
        QVERIFY(c.value("lan").toObject().value("token").toString().size() >= 32);
        QCOMPARE(c.value("lan").toObject().value("port").toInt(), 8766);
    }

    void pageIdsAreUniqueAndWidgetsStayInTheGrid()
    {
        ConfigStore store(write(R"({"pages":[{"title":"A B","widgets":[{"type":"clock","x":99,"y":99,"w":99,"h":99}]},{"title":"A B","widgets":[]}]})"));
        const QJsonArray pages = store.get().value("pages").toArray();

        QCOMPARE(pages.at(0).toObject().value("id").toString(), QStringLiteral("a-b"));
        QCOMPARE(pages.at(1).toObject().value("id").toString(), QStringLiteral("a-b-2"));

        const QJsonObject w = pages.at(0).toObject().value("widgets").toArray().at(0).toObject();

        QVERIFY(w.value("x").toInt() + w.value("w").toInt() <= ConfigStore::Cols);
        QVERIFY(w.value("y").toInt() + w.value("h").toInt() <= ConfigStore::MaxRows);
    }

    void publicViewHidesCommands()
    {
        ConfigStore store(write(R"({"shortcuts":[{"id":"t","label":"T","cmd":"rm -rf x","args":"secret"}]})"));
        const QByteArray json = QJsonDocument(store.toPublic()).toJson();

        QVERIFY(!json.contains("rm -rf"));
        QVERIFY(!json.contains("secret"));
        QCOMPARE(store.toPublic().value("shortcuts").toArray().at(0).toObject().value("id").toString(), QStringLiteral("t"));
    }

    void unknownSectionsSurviveASave()
    {
        const QString path = write(R"({"futuro":{"x":1}})");
        ConfigStore store(path);

        QVERIFY(store.save(R"({"futuro":{"x":1},"weather":{"lat":10,"lon":10}})").isEmpty());

        QFile file(path);

        file.open(QIODevice::ReadOnly);

        QCOMPARE(QJsonDocument::fromJson(file.readAll()).object().value("futuro").toObject().value("x").toInt(), 1);
    }

    void usbDeviceChoice()
    {
        ConfigStore any(write(R"({"ignoredDeviceSerials":["BAD"]})"));

        QVERIFY(any.usesUsbDevice("ABC"));
        QVERIFY(!any.usesUsbDevice("BAD"));
        QVERIFY(!any.usesUsbDevice("192.168.1.2:5555"));
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxConfig)

#include "tst_phonebox_config.moc"
