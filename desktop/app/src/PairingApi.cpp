

// own
#include <Lan.hpp>
#include <PairingApi.hpp>
#include <PairRequests.hpp>
#include <QrCode.hpp>

// qt
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>

#define CLASS_NAME "PairingApi"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"

namespace
{
    bool isRoute(const HttpRequest &request, const char *method, const char *path) { return request.method == QLatin1String(method) && request.path.compare(QLatin1String(path), Qt::CaseInsensitive) == 0; }

    /// @brief Lo que el teléfono guarda para conectarse por Wi-Fi.
    QJsonObject connection(const PairingApi::Context &context)
    {
        return QJsonObject{
            {"enabled", true},
            {"pc", context.pc},
            {"port", context.port},
            {"token", context.lan.value(QStringLiteral("token")).toString()},
            {"fingerprint", context.fingerprint},
            {"hosts", QJsonArray::fromStringList(context.hosts)},
            {"macs", QJsonArray::fromStringList(context.macs)},
        };
    }

    bool wifiOn(const PairingApi::Context &context) { return context.lan.value(QStringLiteral("enabled")).toBool() && context.active; }

    /// @brief El Wi-Fi está encendido y el usuario permitió que los teléfonos encuentren este PC y pidan emparejarse.
    bool discoverable(const PairingApi::Context &context) { return wifiOn(context) && context.requests != nullptr && context.lan.value(QStringLiteral("discoverable")).toBool(); }

    QJsonObject bodyOf(const HttpRequest &request) { return QJsonDocument::fromJson(request.body).object(); }

    HttpResponse start(const PairingApi::Context &context, PairingCodes &codes)
    {
        if (!wifiOn(context))
            return HttpResponse::json(QJsonObject{{"enabled", false}, {"configured", context.lan.value(QStringLiteral("enabled")).toBool()}});

        const PairingCodes::Started started = codes.start(QDateTime::currentMSecsSinceEpoch());
        const QString link = PairingCodes::link(context.pc, context.fingerprint, context.port, context.hosts, started.code);

        return HttpResponse::json(QJsonObject{
            {"enabled", true},
            {"pc", context.pc},
            {"hosts", QJsonArray::fromStringList(context.hosts)},
            {"port", context.port},
            {"expiresAt", static_cast<double>(started.expiresAt)},
            {"claims", static_cast<double>(codes.claims())},
            {"attempt", static_cast<double>(started.attempt)},
            {"check", PairingCodes::check(context.fingerprint)},
            {"link", link},
            {"qr", QrCode::encode(link).toSvg()},
        });
    }
} // namespace

HttpResponse PairingApi::handle(const HttpRequest &request, const Context &context, PairingCodes &codes, bool &handled)
{
    handled = true;

    // El teléfono lo pide por el túnel USB y guarda todo lo que necesita para conectarse por Wi-Fi.
    if (isRoute(request, "GET", "/api/pair") && request.localPort == context.usbPort)
        return wifiOn(context) ? HttpResponse::json(connection(context)) : HttpResponse::json(QJsonObject{{"enabled", false}, {"pc", context.pc}});

    if (isRoute(request, "POST", "/api/pair/start"))
        return start(context, codes);

    if (isRoute(request, "POST", "/api/pair/cancel"))
    {
        bool ok = false;
        const qint64 attempt = request.queryValue(QStringLiteral("attempt")).toLongLong(&ok);

        if (!ok)
            return HttpResponse::error(400, QStringLiteral("attempt is required"));

        codes.cancel(attempt);

        return HttpResponse::empty(200);
    }

    if (isRoute(request, "GET", "/api/pair/status"))
        return HttpResponse::json(QJsonObject{{"claims", static_cast<double>(codes.claims())}});

    if (isRoute(request, "POST", "/api/pair/claim"))
    {
        // Cualquiera en el Wi-Fi puede mandar esto sin clave: toda falla es el mismo 403.
        if (!wifiOn(context) || request.body.size() > 1024)
            return HttpResponse::empty(403);

        const QString code = PairingCodes::readClaimCode(request);

        if (code.isEmpty() || !codes.claim(code, QDateTime::currentMSecsSinceEpoch()))
            return HttpResponse::empty(403);

        PHONEBOX_INFO() << "teléfono emparejado por Wi-Fi (" + request.header(QStringLiteral("x-phonebox-model")) + ")";

        return HttpResponse::json(connection(context));
    }

    // El teléfono encontró este PC en la red y pide emparejarse: el PC muestra un número y el usuario lo acepta o no.
    if (isRoute(request, "POST", "/api/pair/request"))
    {
        // Cualquiera en el Wi-Fi puede mandar esto sin clave: lo que no es válido es siempre el mismo 403.
        if (!discoverable(context) || request.body.size() > 1024)
            return HttpResponse::empty(403);

        const QJsonObject body = bodyOf(request);
        PairRequests::Pending pending;
        int status = 400;

        if (!context.requests->begin(body.value(QStringLiteral("name")).toString(), body.value(QStringLiteral("nonce")).toString(), context.fingerprint.toLower(), QDateTime::currentMSecsSinceEpoch(), pending, status))
            return HttpResponse::json(QJsonObject{{"error", status == 429 ? QStringLiteral("too many requests") : status == 409 ? QStringLiteral("another request is waiting") : QStringLiteral("bad request")}}, status);

        // El nombre y el número no se registran: el número solo lo ve quien está frente al PC.
        PHONEBOX_INFO() << "solicitud de emparejamiento";

        return HttpResponse::json(QJsonObject{{"id", pending.id}, {"nonce", pending.agentNonce}, {"expiresAt", static_cast<double>(pending.expiresAt)}});
    }

    if (isRoute(request, "POST", "/api/pair/poll"))
    {
        if (!discoverable(context) || request.body.size() > 1024)
            return HttpResponse::empty(403);

        const QJsonObject body = bodyOf(request);

        switch (context.requests->poll(body.value(QStringLiteral("id")).toString(), body.value(QStringLiteral("nonce")).toString(), QDateTime::currentMSecsSinceEpoch()))
        {
        case PairRequests::State::Accepted:
        {
            QJsonObject answer = connection(context);

            answer[QStringLiteral("state")] = QStringLiteral("accepted");
            PHONEBOX_INFO() << "teléfono emparejado por solicitud (" + request.header(QStringLiteral("x-phonebox-model")) + ")";

            return HttpResponse::json(answer);
        }
        case PairRequests::State::Pending:
            return HttpResponse::json(QJsonObject{{"state", QStringLiteral("pending")}});
        case PairRequests::State::Rejected:
            return HttpResponse::json(QJsonObject{{"state", QStringLiteral("rejected")}});
        case PairRequests::State::Expired:
            return HttpResponse::json(QJsonObject{{"state", QStringLiteral("expired")}});
        case PairRequests::State::Unknown:
            break;
        }

        return HttpResponse::empty(403);
    }

    if (isRoute(request, "GET", "/api/lan"))
    {
        const bool configured = context.lan.value(QStringLiteral("enabled")).toBool();
        const int configuredPort = context.lan.value(QStringLiteral("port")).toInt(8766);
        // Con un puerto que no se pudo abrir, solo un puerto nuevo (o volver a encender el Wi-Fi) pide reiniciar.
        const bool restartNeeded = !context.portProblem.isEmpty() ? configured && configuredPort != context.port : configured != context.active || (context.active && configuredPort != context.port);

        return HttpResponse::json(QJsonObject{
            {"configured", configured},
            {"active", context.active},
            {"port", context.port},
            {"restartNeeded", restartNeeded},
            {"portProblem", context.portProblem.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(context.portProblem)},
            {"hosts", QJsonArray::fromStringList(context.hosts)},
            {"fingerprint", context.active ? QJsonValue(context.fingerprint) : QJsonValue(QJsonValue::Null)},
        });
    }

    handled = false;

    return {};
}
