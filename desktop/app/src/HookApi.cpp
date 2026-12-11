

// own
#include <ClaudeHook.hpp>
#include <HookApi.hpp>
#include <Lan.hpp>

// qt
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>

namespace
{
    bool isRoute(const HttpRequest &request, const char *method, const char *path) { return request.method == QLatin1String(method) && request.path.compare(QLatin1String(path), Qt::CaseInsensitive) == 0; }

    /// @brief Lo que un gancho imprime: nada si no hay decisión.
    void reply(HttpResponder responder, const QJsonObject &output)
    {
        if (!responder.isOpen())
            return;

        responder.send(output.isEmpty() ? HttpResponse::text(QString()) : HttpResponse::json(output));
    }

    /// @brief Termina la tarjeta de @p id si el gancho se cierra antes de tiempo (el usuario contestó en la terminal).
    void cancelOnClose(HttpResponder responder, ApprovalStore &approvals, const QString &id)
    {
        if (id.isEmpty() || responder.connection() == nullptr)
            return;

        QPointer<ApprovalStore> store(&approvals);

        QObject::connect(responder.connection(), &HttpConnection::closed, &approvals, [store, id] {
            if (store)
                store->cancel(id);
        });
    }
} // namespace

bool HookApi::handle(const HttpRequest &request, HttpResponder responder, Context &context)
{
    const QString &path = request.path;
    const bool get = request.method == QLatin1String("GET");

    if (request.method == QLatin1String("POST") && Lan::underPath(path, QStringLiteral("/api/hooks/claude")))
    {
        const QJsonObject input = QJsonDocument::fromJson(request.body).object();
        const ClaudeHook::Settings settings = ClaudeHook::settingsFrom(context.config.get());
        ClaudeHook::Environment environment{context.approvals, context.idleSeconds, context.phoneConnected};
        const auto output = [responder](const QJsonObject &value) { reply(responder, value); };

        if (path.compare(QLatin1String(ClaudeHook::Endpoint), Qt::CaseInsensitive) == 0)
        {
            cancelOnClose(responder, context.approvals, ClaudeHook::permission(input, settings, environment, output));

            return true;
        }

        if (path.compare(QLatin1String(ClaudeHook::StopEndpoint), Qt::CaseInsensitive) == 0)
        {
            cancelOnClose(responder, context.approvals, ClaudeHook::stop(input, settings, environment, output));

            return true;
        }

        if (path.compare(QLatin1String(ClaudeHook::ContinuedEndpoint), Qt::CaseInsensitive) == 0)
        {
            ClaudeHook::continued(input, context.approvals);
            reply(responder, {});

            return true;
        }

        return false;
    }

    if (get && isRoute(request, "GET", "/api/claude/hook"))
    {
        // Las rutas completas están bien aquí: esto solo contesta a los ajustes de este equipo.
        const bool installed = ClaudeHook::installed(context.settingsPath);

        responder.send(HttpResponse::json(QJsonObject{{"installed", installed}, {"path", context.settingsPath}}));

        return true;
    }

    if (isRoute(request, "POST", "/api/claude/hook") || isRoute(request, "DELETE", "/api/claude/hook"))
    {
        const QString error = ClaudeHook::configure(request.method == QLatin1String("POST"), context.port, ClaudeHook::settingsFrom(context.config.get()).timeoutSec, context.settingsPath);

        responder.send(error.isEmpty() ? HttpResponse::empty(200) : HttpResponse::json(QJsonObject{{"error", error}}, 400));

        return true;
    }

    if (get && isRoute(request, "GET", "/api/approvals"))
    {
        responder.send(HttpResponse::json(context.approvals.json()));

        return true;
    }

    // El teléfono contesta una tarjeta: `POST /api/approvals/{id}?decision=allow|deny|always|answer|skip&value=`.
    if (request.method == QLatin1String("POST") && path.startsWith(QStringLiteral("/api/approvals/"), Qt::CaseInsensitive))
    {
        const QString id = path.mid(QStringLiteral("/api/approvals/").size());
        const bool ok = !id.contains(QLatin1Char('/')) && context.approvals.decide(id, request.queryValue(QStringLiteral("decision")), request.queryValue(QStringLiteral("value")), QDateTime::currentMSecsSinceEpoch());

        responder.send(ok ? HttpResponse::empty(200) : HttpResponse::empty(404));

        return true;
    }

    return false;
}
