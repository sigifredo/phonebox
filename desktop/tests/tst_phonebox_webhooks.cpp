

// own
#include <PushStore.hpp>
#include <WebhookApi.hpp>

// qt
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

class TstPhoneboxWebhooks : public QObject
{
    Q_OBJECT

private:
    PushStore store_;

    HttpResponse call(const QString &method, const QString &target, const QByteArray &body = {}, const QString &contentType = {})
    {
        HttpRequest request;
        const QUrl url(target);

        request.method = method;
        request.path = url.path();
        request.query = QUrlQuery(url.query());
        request.body = body;

        if (!contentType.isEmpty())
            request.headers.insert(QStringLiteral("content-type"), contentType);

        bool handled = false;
        const HttpResponse response = WebhookApi::handle(request, store_, handled);

        if (!handled)
            return HttpResponse::empty(0);

        return response;
    }

    static QJsonObject json(const HttpResponse &response) { return QJsonDocument::fromJson(response.body).object(); }

private slots:
    void deleteOneAndAll()
    {
        call("POST", "/api/push/a", "1");
        call("POST", "/api/push/b", "2");

        QCOMPARE(call("DELETE", "/api/push/a").status, 200);
        QVERIFY(store_.get("a").data.isUndefined());
        QCOMPARE(call("DELETE", "/api/push").status, 200);
        QVERIFY(store_.snapshot().isEmpty());
    }

    void gotoPagesStepsAndDevices()
    {
        QCOMPARE(json(call("POST", "/api/goto/home")).value("data").toObject().value("page").toString(), QStringLiteral("home"));
        QCOMPARE(json(call("POST", "/api/goto/home?countdown=99")).value("data").toObject().value("countdown").toInt(), 30);
        QCOMPARE(json(call("POST", "/api/goto/next")).value("data").toObject().value("step").toString(), QStringLiteral("next"));

        const QJsonObject devices = json(call("POST", "/api/goto/ai?device=a1&device=b2&device=mal!")).value("data").toObject();

        QCOMPARE(devices.value("devices").toArray().size(), 2);
    }

    void notifyNeedsATextOrATitle()
    {
        QCOMPARE(call("POST", "/api/notify", "{\"level\":\"warn\"}", "application/json").status, 400);

        const QJsonObject event = json(call("POST", "/api/notify", "Listo"));

        QCOMPARE(event.value("kind").toString(), QStringLiteral("notify"));
        QCOMPARE(event.value("data").toObject().value("text").toString(), QStringLiteral("Listo"));
        QCOMPARE(json(call("POST", "/api/notify", "{\"title\":\"T\"}", "application/json")).value("data").toObject().value("title").toString(), QStringLiteral("T"));
    }

    void otherPathsAreNotWebhooks() { QCOMPARE(call("GET", "/api/state").status, 0); }

    void pushPlainJsonAndQueryValues()
    {
        QCOMPARE(call("POST", "/api/push/a", "21.5").status, 200);
        QCOMPARE(store_.get("a").data.toDouble(), 21.5);

        QCOMPARE(call("POST", "/api/push/b", "{\"x\": [1, 2]}", "application/json").status, 200);
        QCOMPARE(store_.get("b").data.toObject().value("x").toArray().size(), 2);

        QCOMPARE(call("PUT", "/api/push/c?value=true").status, 200);
        QCOMPARE(store_.get("c").data.toBool(), true);

        QCOMPARE(call("POST", "/api/push/d", "hola mundo ").status, 200);
        QCOMPARE(store_.get("d").data.toString(), QStringLiteral("hola mundo"));

        QCOMPARE(call("POST", "/api/push/e?ttl=60", "1").status, 200);
        QVERIFY(store_.get("e").expiresAt > 0);

        const QJsonObject list = json(call("GET", "/api/push"));

        QVERIFY(list.value("items").toObject().contains("a"));
        QVERIFY(list.value("version").toDouble() > 0);
    }

    void pushRefusesBadInput()
    {
        QCOMPARE(call("POST", "/api/push/x", "{", "application/json").status, 400);
        QCOMPARE(call("POST", "/api/push/mala%20clave", "1").status, 400);
        QCOMPARE(call("POST", "/api/push/x", QByteArray(70000, 'a')).status, 400);
        QCOMPARE(call("DELETE", "/api/push/nunca-existio").status, 404);
        QCOMPARE(call("GET", "/api/push/nunca-existio").status, 404);
    }

    void refreshAndReload()
    {
        QCOMPARE(json(call("POST", "/api/refresh")).value("kind").toString(), QStringLiteral("refresh"));
        QCOMPARE(json(call("POST", "/api/refresh?reload=1")).value("kind").toString(), QStringLiteral("reload"));
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxWebhooks)

#include "tst_phonebox_webhooks.moc"
