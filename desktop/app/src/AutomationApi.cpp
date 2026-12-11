

// own
#include <AutomationApi.hpp>
#include <ChargeGuard.hpp>
#include <PhoneBattery.hpp>
#include <RuleEngine.hpp>

// qt
#include <QJsonDocument>
#include <QJsonObject>

HttpResponse AutomationApi::handle(const HttpRequest &request, Context &context, bool &handled)
{
    handled = true;

    const QString &path = request.path;
    const bool get = request.method == QLatin1String("GET") || request.method == QLatin1String("HEAD");
    const bool post = request.method == QLatin1String("POST");

    // El teléfono informa de su batería (protección de carga y reglas).
    if (post && path == QLatin1String("/api/phone/battery"))
    {
        bool ok = false;
        const int level = request.queryValue(QStringLiteral("level")).toInt(&ok);

        if (!ok)
            return HttpResponse::error(400, QStringLiteral("bad request"));

        bool hasTemp = false;
        const double temp = request.queryValue(QStringLiteral("temp")).toDouble(&hasTemp);
        const QString plugged = request.queryValue(QStringLiteral("plugged")).toLower();

        PhoneBattery::report(level, plugged == QLatin1String("true") || plugged == QLatin1String("1"), hasTemp ? temp : -1, request.queryValue(QStringLiteral("source")), request.queryValue(QStringLiteral("usb")));

        return HttpResponse::empty(200);
    }

    if (get && path == QLatin1String("/api/charge"))
        return HttpResponse::json(context.charge.status());

    if (post && path == QLatin1String("/api/charge/test"))
    {
        const QString action = request.queryValue(QStringLiteral("action"));

        if (action != QLatin1String("on") && action != QLatin1String("off"))
            return HttpResponse::json(QJsonObject{{"error", QStringLiteral("unknown action")}}, 400);

        const QString error = context.charge.switchPower(action);

        return error.isEmpty() ? HttpResponse::json(QJsonObject{{"ok", true}}) : HttpResponse::json(QJsonObject{{"error", error}}, 400);
    }

    // Pausa todas las reglas un rato; minutes=0 las reanuda.
    if (post && path == QLatin1String("/api/rules/pause"))
    {
        bool ok = false;
        const int minutes = request.queryValue(QStringLiteral("minutes")).toInt(&ok);

        context.rules.pause(ok ? minutes : 60);

        const qint64 until = context.rules.pausedUntil();

        return HttpResponse::json(QJsonObject{{"pausedUntil", until == 0 ? QJsonValue(QJsonValue::Null) : QJsonValue(static_cast<double>(until))}});
    }

    // Ajustes › Reglas › Probar: hace la acción de una regla una vez (la regla puede estar sin guardar).
    if (post && path == QLatin1String("/api/rules/test"))
    {
        const QJsonDocument document = QJsonDocument::fromJson(request.body);
        QJsonObject rule = document.object();

        if (!document.isObject() || !RuleEngine::actions().contains(rule.value(QStringLiteral("then")).toString()))
            return HttpResponse::json(QJsonObject{{"error", QStringLiteral("unknown action")}}, 400);

        if (rule.value(QStringLiteral("then")).toString() == QLatin1String("night"))
            return HttpResponse::json(QJsonObject{{"error", QStringLiteral("the night screen requires an active rule")}}, 400);

        if (rule.value(QStringLiteral("id")).toString().trimmed().isEmpty())
            rule[QStringLiteral("id")] = QStringLiteral("test");

        context.rules.test(rule);

        return HttpResponse::json(QJsonObject{{"ok", true}});
    }

    handled = false;

    return {};
}
