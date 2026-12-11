

// own
#include <AppPaths.hpp>
#include <CursorHook.hpp>
#include <LooseJson.hpp>

// qt
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

namespace
{
    const QStringList Events = {QStringLiteral("beforeShellExecution"), QStringLiteral("beforeMCPExecution")};

    int count(const QString &path)
    {
        QFile file(path);

        if (!file.open(QIODevice::ReadOnly))
            return 0;

        const QJsonObject hooks = LooseJson::parse(file.readAll()).object().value(QStringLiteral("hooks")).toObject();
        int found = 0;

        for (const QString &event : Events)
            for (const QJsonValue &hook : hooks.value(event).toArray())
                if (ClaudeHook::isOurs(hook, QLatin1String(CursorHook::Endpoint)))
                {
                    ++found;

                    break;
                }

        return found;
    }

    /// @brief `tool_input` es un texto JSON en `beforeMCPExecution`: un objeto si lo parece, y si no se muestra como llegó.
    QJsonObject toolInput(const QJsonObject &input)
    {
        const QJsonValue value = input.value(QStringLiteral("tool_input"));

        if (value.isObject())
            return value.toObject();

        if (!value.isString())
            return {};

        const QJsonDocument document = QJsonDocument::fromJson(value.toString().toUtf8());

        return document.isObject() ? document.object() : QJsonObject{{"input", value.toString()}};
    }
} // namespace

QString CursorHook::configure(bool install, int port, int timeoutSec, const QString &path)
{
    QFile file(path);
    QByteArray text;

    if (file.open(QIODevice::ReadOnly))
    {
        text = file.readAll();
        file.close();
    }
    else if (!install)
    {
        return {};
    }

    if (!install && text.trimmed().isEmpty())
        return {};

    QJsonObject root;

    if (!text.trimmed().isEmpty())
    {
        const QJsonDocument document = LooseJson::parse(text);

        if (!document.isObject())
            return QStringLiteral("hooks.json is not a JSON object");

        root = document.object();

        if (root.contains(QStringLiteral("hooks")) && !root.value(QStringLiteral("hooks")).isObject())
            return QStringLiteral("\"hooks\" in hooks.json is not a JSON object");

        // Nada de PhoneBox que quitar: el archivo se queda como lo escribió el usuario.
        if (!install && count(path) == 0)
            return {};

        // Solo del dueño: los comandos de otros ganchos pueden llevar claves.
        AppPaths::writePrivate(path + QStringLiteral(".phonebox.bak"), text);
    }

    QJsonObject hooks = root.value(QStringLiteral("hooks")).toObject();

    for (const QString &event : Events)
    {
        if (hooks.contains(event) && !hooks.value(event).isArray())
            return QStringLiteral("\"hooks.%1\" in hooks.json is not a list").arg(event);

        QJsonArray list;

        for (const QJsonValue &hook : hooks.value(event).toArray())
            if (!ClaudeHook::isOurs(hook, QLatin1String(Endpoint)))
                list.append(hook);

        if (install)
        {
            // `|| true`: con el agente cerrado curl sale con 7; Cursor dejaría correr el comando, pero registraría el gancho como fallido cada vez.
            list.append(QJsonObject{{"command", QStringLiteral("curl -s --noproxy 127.0.0.1 --max-time 3600 -X POST http://127.0.0.1:%1%2 -H \"Content-Type: application/json\" --data-binary \"@-\" || true").arg(port).arg(QLatin1String(Endpoint))},
                                    {"timeout", qBound(10, timeoutSec, 3600) + 15}});
        }

        if (list.isEmpty())
            hooks.remove(event);
        else
            hooks[event] = list;
    }

    if (hooks.isEmpty())
        root.remove(QStringLiteral("hooks"));
    else
        root[QStringLiteral("hooks")] = hooks;

    // Cursor ignora un archivo sin versión.
    if (root.contains(QStringLiteral("hooks")) && !root.contains(QStringLiteral("version")))
        root[QStringLiteral("version")] = 1;

    QDir().mkpath(QFileInfo(path).absolutePath());

    return AppPaths::writePrivate(path, QJsonDocument(root).toJson(QJsonDocument::Indented)) ? QString() : QStringLiteral("could not write %1").arg(path);
}

QString CursorHook::handle(const QJsonObject &input, const ClaudeHook::Settings &settings, ClaudeHook::Environment &environment, ClaudeHook::Output output)
{
    const QJsonObject request = toPermissionRequest(input);

    if (!settings.cursorApprovals || request.isEmpty())
    {
        output({});

        return {};
    }

    return ClaudeHook::decide(request, settings, environment, QStringLiteral("Cursor"), -1, [output](const QString &decision) { output(CursorHook::output(decision)); });
}

QString CursorHook::hooksPath() { return QDir::homePath() + QStringLiteral("/.cursor/hooks.json"); }

bool CursorHook::installed(const QString &path) { return count(path) == Events.size(); }

bool CursorHook::installedAny(const QString &path) { return count(path) > 0; }

QJsonObject CursorHook::output(const QString &decision)
{
    if (decision == QLatin1String("allow") || decision == QLatin1String("always"))
        return QJsonObject{{"permission", "allow"}};

    if (decision == QLatin1String("deny"))
        return QJsonObject{{"permission", "deny"}, {"user_message", "Denied from the PhoneBox panel."}, {"agent_message", "The user denied this from the PhoneBox panel on their phone."}};

    return {};
}

QJsonObject CursorHook::toPermissionRequest(const QJsonObject &input)
{
    QString cwd = input.value(QStringLiteral("cwd")).toString();

    // Cursor puede mandar `cwd` vacío: la carpeta del espacio de trabajo es lo mejor para el nombre del proyecto.
    if (cwd.isEmpty())
        cwd = input.value(QStringLiteral("workspace_roots")).toArray().first().toString();

    QJsonObject request{{"cwd", cwd}, {"session_id", input.value(QStringLiteral("conversation_id")).toString()}};
    const QString event = input.value(QStringLiteral("hook_event_name")).toString();

    if (event == QLatin1String("beforeShellExecution"))
    {
        const QString command = input.value(QStringLiteral("command")).toString();

        if (command.isEmpty())
            return {};

        request[QStringLiteral("tool_name")] = QStringLiteral("Bash");
        request[QStringLiteral("tool_input")] = QJsonObject{{"command", command}};
    }
    else if (event == QLatin1String("beforeMCPExecution"))
    {
        request[QStringLiteral("tool_name")] = QStringLiteral("mcp__%1__%2").arg(input.value(QStringLiteral("mcp_server_name")).toString(QStringLiteral("mcp")), input.value(QStringLiteral("tool_name")).toString(QStringLiteral("tool")));
        request[QStringLiteral("tool_input")] = toolInput(input);
    }
    else
    {
        return {};
    }

    return request;
}
