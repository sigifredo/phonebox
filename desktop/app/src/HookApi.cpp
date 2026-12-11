

// own
#include <ClaudeHook.hpp>
#include <CodexHook.hpp>
#include <CursorHook.hpp>
#include <HookApi.hpp>
#include <Lan.hpp>
#include <PiHook.hpp>
#include <WorkBuddyHook.hpp>

// qt
#include <QDateTime>
#include <QJsonArray>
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

    // GitHub Copilot CLI: el puente registra una solicitud, la consulta y puede cancelarla.
    if (Lan::underPath(path, QLatin1String(CopilotApprovals::Endpoint)))
    {
        const QString rest = path.mid(QString::fromLatin1(CopilotApprovals::Endpoint).size());
        const QString session = request.queryValue(QStringLiteral("session"));

        if (request.method == QLatin1String("POST") && rest.isEmpty())
        {
            const auto [status, body] = context.copilot.create(request.body);

            responder.send(HttpResponse::json(body, status));

            return true;
        }

        if (get && rest == QLatin1String("/history"))
        {
            responder.send(HttpResponse::json(context.copilot.history()));

            return true;
        }

        if (rest.size() > 1 && rest.startsWith(QLatin1Char('/')) && !rest.mid(1).contains(QLatin1Char('/')))
        {
            const QString id = rest.mid(1);

            if (get)
            {
                const QJsonObject state = context.copilot.get(id, session);

                responder.send(state.isEmpty() ? HttpResponse::empty(404) : HttpResponse::json(state));

                return true;
            }

            if (request.method == QLatin1String("DELETE"))
            {
                responder.send(HttpResponse::empty(context.copilot.cancel(id, session) ? 200 : 404));

                return true;
            }
        }

        return false;
    }

    // Los demás agentes: su gancho de permisos espera al teléfono igual que el de Claude Code.
    if (request.method == QLatin1String("POST") && path.startsWith(QStringLiteral("/api/hooks/"), Qt::CaseInsensitive))
    {
        const QJsonObject input = QJsonDocument::fromJson(request.body).object();
        const ClaudeHook::Settings settings = ClaudeHook::settingsFrom(context.config.get());
        ClaudeHook::Environment environment{context.approvals, context.idleSeconds, context.phoneConnected};
        const auto output = [responder](const QJsonObject &value) { reply(responder, value); };
        QString id;

        if (path.compare(QLatin1String(CodexHook::Endpoint), Qt::CaseInsensitive) == 0)
            id = CodexHook::handle(input, settings, environment, output);
        else if (path.compare(QLatin1String(CursorHook::Endpoint), Qt::CaseInsensitive) == 0)
            id = CursorHook::handle(input, settings, environment, output);
        else if (path.compare(QLatin1String(PiHook::Endpoint), Qt::CaseInsensitive) == 0)
            id = PiHook::handle(input, settings, environment, output);
        else if (path.compare(QLatin1String(WorkBuddyHook::Endpoint), Qt::CaseInsensitive) == 0)
            id = WorkBuddyHook::handle(input, settings, context.config, environment, output);
        else
            return false;

        cancelOnClose(responder, context.approvals, id);

        return true;
    }

    // Instalar y quitar los ganchos de cada agente, y si están puestos.
    const int timeout = ClaudeHook::settingsFrom(context.config.get()).timeoutSec;
    const bool install = request.method == QLatin1String("POST");
    const bool change = install || request.method == QLatin1String("DELETE");
    const auto done = [&responder](const QString &error) { responder.send(error.isEmpty() ? HttpResponse::empty(200) : HttpResponse::json(QJsonObject{{"error", error}}, 400)); };

    if (isRoute(request, "GET", "/api/codex/hook"))
    {
        responder.send(HttpResponse::json(QJsonObject{{"installed", CodexHook::installed()}, {"path", CodexHook::hooksPath()}}));

        return true;
    }

    if (change && path.compare(QStringLiteral("/api/codex/hook"), Qt::CaseInsensitive) == 0)
    {
        done(CodexHook::configure(install, context.port, timeout));

        return true;
    }

    if (isRoute(request, "GET", "/api/cursor/hook"))
    {
        const QString file = CursorHook::hooksPath();
        const bool any = CursorHook::installedAny(file);

        responder.send(HttpResponse::json(QJsonObject{{"installed", any}, {"paths", QJsonArray{QJsonObject{{"path", file}, {"installed", any}, {"complete", CursorHook::installed(file)}, {"running", true}}}}}));

        return true;
    }

    if (change && path.compare(QStringLiteral("/api/cursor/hook"), Qt::CaseInsensitive) == 0)
    {
        done(CursorHook::configure(install, context.port, timeout, CursorHook::hooksPath()));

        return true;
    }

    if (isRoute(request, "GET", "/api/pi/hook"))
    {
        QJsonArray paths;
        QString shown;
        bool any = false;

        for (const PiHook::Target &t : PiHook::targets())
        {
            paths.append(QJsonObject{{"label", t.label}, {"path", t.path}, {"exists", t.exists}, {"installed", t.installed}});
            any |= t.installed;

            if (shown.isEmpty() || (t.installed && !any))
                shown = t.path;
        }

        responder.send(HttpResponse::json(QJsonObject{{"installed", any}, {"path", shown}, {"paths", paths}}));

        return true;
    }

    if (change && path.compare(QStringLiteral("/api/pi/hook"), Qt::CaseInsensitive) == 0)
    {
        done(PiHook::configureAll(install, context.port, timeout));

        return true;
    }

    if (isRoute(request, "GET", "/api/workbuddy/hook"))
    {
        responder.send(HttpResponse::json(QJsonObject{{"installed", WorkBuddyHook::installed()}, {"path", WorkBuddyHook::settingsPath()}}));

        return true;
    }

    if (change && path.compare(QStringLiteral("/api/workbuddy/hook"), Qt::CaseInsensitive) == 0)
    {
        done(WorkBuddyHook::configure(install, context.port, timeout));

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
