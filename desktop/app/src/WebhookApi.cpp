

// own
#include <Lan.hpp>
#include <WebhookApi.hpp>
#include <WebhookBody.hpp>

// qt
#include <QJsonArray>
#include <QJsonObject>

namespace
{
    bool isMethod(const HttpRequest &request, const char *method) { return request.method == QLatin1String(method); }

    QJsonArray toArray(const QStringList &values)
    {
        QJsonArray array;

        for (const QString &value : values)
            array.append(value);

        return array;
    }

    HttpResponse eventResponse(const PushStore::Event &event) { return HttpResponse::json(PushStore::toJson(event)); }

    HttpResponse push(const HttpRequest &request, PushStore &store)
    {
        const QString rest = request.path.mid(QStringLiteral("/api/push").size());

        if (rest.isEmpty())
        {
            if (isMethod(request, "GET"))
                return HttpResponse::json(QJsonObject{{"version", static_cast<double>(store.version())}, {"items", store.snapshot()}});

            if (isMethod(request, "DELETE"))
            {
                store.clear();

                return HttpResponse::empty(200);
            }

            return HttpResponse::empty(405);
        }

        const QString key = rest.mid(1);

        if (isMethod(request, "GET"))
        {
            const PushStore::Item item = store.get(key);

            return item.data.isUndefined() ? HttpResponse::empty(404) : HttpResponse::json(PushStore::toJson(item));
        }

        if (isMethod(request, "DELETE"))
            return HttpResponse::empty(store.remove(key) ? 200 : 404);

        if (!isMethod(request, "POST") && !isMethod(request, "PUT"))
            return HttpResponse::empty(405);

        QString error;
        const QJsonValue data = WebhookBody::read(request, error);

        if (!error.isEmpty())
            return HttpResponse::error(400, error);

        bool ok = false;
        const int ttl = request.queryValue(QStringLiteral("ttl")).toInt(&ok);

        error = store.set(key, data, ok ? ttl : 0);

        if (!error.isEmpty())
            return HttpResponse::error(400, error);

        return HttpResponse::json(QJsonObject{{"ok", true}, {"key", key}, {"version", static_cast<double>(store.version())}});
    }

    HttpResponse notify(const HttpRequest &request, PushStore &store)
    {
        QString error;
        const QJsonValue data = WebhookBody::read(request, error);

        if (!error.isEmpty())
            return HttpResponse::error(400, error);

        QJsonObject payload;

        if (data.isObject())
            payload = data.toObject();
        else
            payload = QJsonObject{{"text", data.isString() ? data.toString() : data.isBool() ? QString(data.toBool() ? QStringLiteral("True") : QStringLiteral("False")) : data.isDouble() ? QString::number(data.toDouble()) : QString()}};

        if (!payload.contains(QStringLiteral("text")) && !payload.contains(QStringLiteral("title")))
            return HttpResponse::error(400, QStringLiteral("give a text or a title"));

        return eventResponse(store.publish(QStringLiteral("notify"), payload));
    }

    HttpResponse go(const HttpRequest &request, PushStore &store)
    {
        const QString page = request.path.mid(QStringLiteral("/api/goto/").size());

        if (page == QLatin1String("next") || page == QLatin1String("prev"))
            return eventResponse(store.publish(QStringLiteral("goto"), QJsonObject{{"step", page}}));

        QJsonObject payload{{"page", page}};
        bool ok = false;
        const int countdown = request.queryValue(QStringLiteral("countdown")).toInt(&ok);

        // Sin cuenta atrás el teléfono la hace como para una regla; con 0 cambia al instante.
        payload.insert(QStringLiteral("countdown"), ok ? QJsonValue(qBound(0, countdown, 30)) : QJsonValue(QJsonValue::Null));

        QStringList devices;

        for (const QString &value : request.query.allQueryItemValues(QStringLiteral("device"), QUrl::FullyDecoded))
            devices.append(value);

        devices = PushStore::deviceIds(devices);

        if (!devices.isEmpty())
            payload.insert(QStringLiteral("devices"), toArray(devices));

        return eventResponse(store.publish(QStringLiteral("goto"), payload));
    }
} // namespace

HttpResponse WebhookApi::handle(const HttpRequest &request, PushStore &store, bool &handled)
{
    handled = true;

    if (Lan::underPath(request.path, QStringLiteral("/api/push")))
        return push(request, store);

    if (request.path.compare(QStringLiteral("/api/notify"), Qt::CaseInsensitive) == 0 && isMethod(request, "POST"))
        return notify(request, store);

    if (Lan::underPath(request.path, QStringLiteral("/api/goto")) && request.path.size() > QStringLiteral("/api/goto/").size() && isMethod(request, "POST"))
        return go(request, store);

    if (request.path.compare(QStringLiteral("/api/refresh"), Qt::CaseInsensitive) == 0 && isMethod(request, "POST"))
    {
        const QString reload = request.queryValue(QStringLiteral("reload"));

        return eventResponse(store.publish(reload == QLatin1String("1") || reload.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0 ? QStringLiteral("reload") : QStringLiteral("refresh")));
    }

    handled = false;

    return {};
}
