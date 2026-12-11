

// own
#include <AppPaths.hpp>
#include <ClaudeHook.hpp>
#include <LooseJson.hpp>

// qt
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>

#define CLASS_NAME "ClaudeHook"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"

namespace
{
    constexpr int MaxQuestionDetail = 3000;
    const QString Source = QStringLiteral("Claude Code");

    QString head(const QString &text, int lines)
    {
        const QStringList all = text.split(QLatin1Char('\n'));

        if (all.size() <= lines)
            return text;

        return all.mid(0, lines).join(QLatin1Char('\n')) + QStringLiteral("\n… (%1 more lines)").arg(all.size() - lines);
    }

    QString projectName(const QString &cwd)
    {
        QString trimmed = cwd;

        while (trimmed.endsWith(QLatin1Char('/')) || trimmed.endsWith(QLatin1Char('\\')))
            trimmed.chop(1);

        return trimmed.section(QRegularExpression(QStringLiteral("[/\\\\]")), -1);
    }

    /// @brief El texto nuevo de una edición, nunca el que se quita.
    QString newText(const QJsonObject &input)
    {
        QStringList added;

        for (const char *key : {"new_string", "newText"})
            if (input.value(QLatin1String(key)).isString())
                added.append(input.value(QLatin1String(key)).toString());

        for (const QJsonValue &edit : input.value(QStringLiteral("edits")).toArray())
            for (const char *key : {"newText", "new_string"})
                if (edit.toObject().value(QLatin1String(key)).isString())
                    added.append(edit.toObject().value(QLatin1String(key)).toString());

        return added.join(QStringLiteral("\n\n"));
    }

    QString command(int port, const QString &endpoint, bool quick)
    {
        // --noproxy: un proxy de la configuración de curl del usuario nunca debe recibir la petición, que lleva el comando y las rutas por las que se pregunta.
        return QStringLiteral("curl -s --noproxy 127.0.0.1 --max-time %1 -X POST http://127.0.0.1:%2%3 -H \"Content-Type: application/json\" --data-binary \"@-\"").arg(quick ? 3 : 3600).arg(port).arg(endpoint);
    }

    bool has(const QJsonObject &hooks, const QString &event, const QString &endpoint)
    {
        for (const QJsonValue &group : hooks.value(event).toArray())
            for (const QJsonValue &hook : group.toObject().value(QStringLiteral("hooks")).toArray())
                if (ClaudeHook::isOurs(hook, endpoint))
                    return true;

        return false;
    }

    /// @brief Quita nuestros ganchos de @p event y, con @p hook, pone uno nuevo. Un valor del usuario con otra forma se respeta y el evento se deja fuera.
    void configureEvent(QJsonObject &hooks, const QString &event, const QString &endpoint, bool install, const QJsonObject &hook, bool matcher)
    {
        if (hooks.contains(event) && !hooks.value(event).isArray())
            return;

        QJsonArray groups = hooks.value(event).toArray();
        QJsonArray kept;

        for (const QJsonValue &group : groups)
        {
            QJsonObject object = group.toObject();
            QJsonArray list;

            for (const QJsonValue &item : object.value(QStringLiteral("hooks")).toArray())
                if (!ClaudeHook::isOurs(item, endpoint))
                    list.append(item);

            if (!group.isObject() || !object.contains(QStringLiteral("hooks")))
            {
                kept.append(group);
            }
            else if (!list.isEmpty())
            {
                object[QStringLiteral("hooks")] = list;
                kept.append(object);
            }
        }

        if (install)
        {
            QJsonObject group{{"hooks", QJsonArray{hook}}};

            if (matcher)
                group[QStringLiteral("matcher")] = QStringLiteral("*");

            kept.append(group);
        }

        if (kept.isEmpty())
            hooks.remove(event);
        else
            hooks[event] = kept;
    }

    QJsonObject hookEntry(int port, const QString &endpoint, int timeout, bool quick, bool exitZero)
    {
        return QJsonObject{{"type", "command"}, {"command", command(port, endpoint, quick) + (exitZero ? QStringLiteral(" || exit 0") : QString())}, {"timeout", timeout}};
    }
} // namespace

std::optional<ClaudeHook::Question> ClaudeHook::answerableQuestion(const QJsonObject &toolInput)
{
    constexpr int MaxOptions = 10;
    constexpr int MaxLabel = 200;
    constexpr int MaxDescription = 1000;
    const auto only = [](const QJsonObject &object, std::initializer_list<const char *> names) {
        for (auto it = object.begin(); it != object.end(); ++it)
        {
            bool known = false;

            for (const char *name : names)
                known |= it.key() == QLatin1String(name);

            if (!known)
                return false;
        }

        return true;
    };

    if (!only(toolInput, {"questions"}) || !toolInput.value(QStringLiteral("questions")).isArray() || toolInput.value(QStringLiteral("questions")).toArray().size() != 1)
        return std::nullopt;

    const QJsonObject question = toolInput.value(QStringLiteral("questions")).toArray().at(0).toObject();
    const QString text = question.value(QStringLiteral("question")).toString();

    if (!only(question, {"question", "header", "options", "multiSelect"}) || text.isEmpty())
        return std::nullopt;

    if (question.contains(QStringLiteral("header")) && !question.value(QStringLiteral("header")).isString())
        return std::nullopt;

    if (question.contains(QStringLiteral("multiSelect")) && (!question.value(QStringLiteral("multiSelect")).isBool() || question.value(QStringLiteral("multiSelect")).toBool()))
        return std::nullopt;

    const QJsonArray options = question.value(QStringLiteral("options")).toArray();

    if (!question.value(QStringLiteral("options")).isArray() || options.isEmpty() || options.size() > MaxOptions)
        return std::nullopt;

    Question result;

    result.text = text;

    for (const QJsonValue &value : options)
    {
        const QJsonObject option = value.toObject();
        const QString label = option.value(QStringLiteral("label")).toString();
        const QString description = option.value(QStringLiteral("description")).toString();

        if (!value.isObject() || !only(option, {"label", "description"}) || label.isEmpty() || label.size() > MaxLabel || option.contains(QStringLiteral("description")) != option.value(QStringLiteral("description")).isString() || description.size() > MaxDescription)
            return std::nullopt;

        for (const ApprovalStore::Option &known : result.options)
            if (known.value == label)
                return std::nullopt;

        result.options.append({description, label, label});
    }

    // El teléfono solo contesta una pregunta cuyo texto completo muestra (`questionDetail` corta uno más largo).
    if (questionDetail(toolInput).size() > MaxQuestionDetail)
        return std::nullopt;

    return result;
}

bool ClaudeHook::card(const QJsonObject &input, const Settings &settings, ApprovalStore::Approval &out, const QString &source, int timeoutSec)
{
    if (input.isEmpty())
        return false;

    const QString tool = input.value(QStringLiteral("tool_name")).toString(QStringLiteral("a tool"));
    const QJsonObject toolInput = input.value(QStringLiteral("tool_input")).toObject();
    QString cwd = input.value(QStringLiteral("cwd")).toString().trimmed();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    // AskUserQuestion es una pregunta, no un permiso: «Permitir» solo abriría la misma pregunta en la terminal.
    const bool question = tool == QLatin1String("AskUserQuestion");

    out = ApprovalStore::Approval();
    out.createdAt = now;
    out.cwd = cwd.size() <= 1000 ? cwd : QStringLiteral("…") + cwd.right(999);
    out.description = toolInput.value(QStringLiteral("description")).toString();
    out.detail = question ? questionDetail(toolInput) : detail(tool, toolInput);
    out.expiresAt = now + qBound(10, timeoutSec < 0 ? settings.timeoutSec : timeoutSec, 3600) * 1000LL;
    out.highRisk = !question && isHighRisk(tool);
    out.id = ApprovalStore::newId();
    out.kind = question ? QStringLiteral("question") : QStringLiteral("permission");
    out.project = projectName(cwd);
    out.session = input.value(QStringLiteral("session_id")).toString();
    out.source = source;
    out.tool = toolTitle(tool);

    return true;
}

QString ClaudeHook::configure(bool install, int port, int timeoutSec, const QString &path, const QString &endpoint)
{
    QJsonObject root;
    QFile file(path);
    const bool exists = file.open(QIODevice::ReadOnly);
    QByteArray text;

    if (exists)
    {
        text = file.readAll();
        file.close();
    }

    // Nada que quitar de un archivo que no existe o está vacío: no se crea uno para eso.
    if (!install && text.trimmed().isEmpty())
        return {};

    if (!text.trimmed().isEmpty())
    {
        QJsonParseError error;
        const QJsonDocument document = LooseJson::parse(text, &error);

        if (error.error != QJsonParseError::NoError || !document.isObject())
            return QStringLiteral("settings.json is not a JSON object");

        root = document.object();

        if (root.contains(QStringLiteral("hooks")) && !root.value(QStringLiteral("hooks")).isObject())
            return QStringLiteral("\"hooks\" in settings.json is not a JSON object");

        // El archivo puede tener claves de API (su sección `env`): la copia también es solo del dueño.
        AppPaths::writePrivate(path + QStringLiteral(".phonebox.bak"), text);
    }

    QJsonObject hooks = root.value(QStringLiteral("hooks")).toObject();
    const int wait = qBound(10, timeoutSec, 3600) + 15;

    if (hooks.contains(QStringLiteral("PermissionRequest")) && !hooks.value(QStringLiteral("PermissionRequest")).isArray())
        return QStringLiteral("\"hooks.PermissionRequest\" in settings.json is not a list");

    configureEvent(hooks, QStringLiteral("PermissionRequest"), endpoint, install, hookEntry(port, endpoint, wait, false, false), true);

    // Solo el gancho de Claude Code retira tarjetas y pone la de respuesta; los demás agentes (Codex, WorkBuddy) solo piden permisos.
    if (endpoint == QLatin1String(Endpoint))
    {
        // Los eventos que retiran una tarjeta: cortos (el agente contesta al momento) y sin bloquear nunca a Claude Code. «|| exit 0»: con el agente cerrado, curl
        // falla tras cada herramienta y Claude Code lo mostraría como un error del gancho.
        for (const char *event : {"PostToolUse", "Stop", "UserPromptSubmit"})
            configureEvent(hooks, QLatin1String(event), QLatin1String(ContinuedEndpoint), install, hookEntry(port, QLatin1String(ContinuedEndpoint), 10, true, true), QLatin1String(event) == QLatin1String("PostToolUse"));

        // El gancho de respuesta espera lo que una tarjeta de permiso; se instala siempre, y con la opción apagada el agente contesta al momento.
        configureEvent(hooks, QStringLiteral("Stop"), QLatin1String(StopEndpoint), install, hookEntry(port, QLatin1String(StopEndpoint), wait, false, true), false);
    }

    if (hooks.isEmpty())
        root.remove(QStringLiteral("hooks"));
    else
        root[QStringLiteral("hooks")] = hooks;

    QDir().mkpath(QFileInfo(path).absolutePath());

    if (!AppPaths::writePrivate(path, QJsonDocument(root).toJson(QJsonDocument::Indented)))
        return QStringLiteral("could not write %1").arg(path);

    PHONEBOX_INFO() << (install ? "ganchos instalados en " : "ganchos quitados de ") + path;

    return {};
}

int ClaudeHook::continued(const QJsonObject &input, ApprovalStore &approvals)
{
    const QString session = input.value(QStringLiteral("session_id")).toString();

    if (session.isEmpty())
        return 0;

    const QString event = input.value(QStringLiteral("hook_event_name")).toString();

    // `Stop` corre este gancho y el de respuesta a la vez: la tarjeta de respuesta que el otro está poniendo se queda.
    if (event == QLatin1String("Stop"))
        return approvals.withdraw(Source, session, {}, {}, QLatin1String(ReplyTitle));

    if (event != QLatin1String("PostToolUse"))
        return approvals.withdraw(Source, session);

    const QString tool = input.value(QStringLiteral("tool_name")).toString(QStringLiteral("a tool"));
    const QJsonObject toolInput = input.value(QStringLiteral("tool_input")).toObject();

    // Mismo título y detalle que puso la tarjeta: no hay un id de solicitud con que compararlos.
    return approvals.withdraw(Source, session, toolTitle(tool), tool == QLatin1String("AskUserQuestion") ? questionDetail(toolInput) : detail(tool, toolInput));
}

QString ClaudeHook::decide(const QJsonObject &input, const Settings &settings, Environment &environment, const QString &source, int timeoutSec, Decision done)
{
    ApprovalStore::Approval approval;

    if (!card(input, settings, approval, source, timeoutSec))
    {
        done({});

        return {};
    }

    if (!environment.phoneConnected())
    {
        // Se dice en el registro: un permiso que nunca llega al teléfono es invisible si no.
        PHONEBOX_INFO() << QStringLiteral("permiso de %1 dejado al equipo: no hay teléfono conectado").arg(source);
        done({});

        return {};
    }

    return environment.approvals.ask(approval, [done](const QString &decision) {
        done(decision == QLatin1String("allow") || decision == QLatin1String("always") || decision == QLatin1String("deny") ? decision : QString());
    });
}

QJsonObject ClaudeHook::decisionOutput(const QString &decision)
{
    // «always» (el «Permitir siempre» de otros agentes) no existe en Claude Code: permite una vez, como «allow».
    if (decision == QLatin1String("allow") || decision == QLatin1String("always"))
        return QJsonObject{{"hookSpecificOutput", QJsonObject{{"hookEventName", "PermissionRequest"}, {"decision", QJsonObject{{"behavior", "allow"}}}}}};

    if (decision == QLatin1String("deny"))
        return QJsonObject{{"hookSpecificOutput", QJsonObject{{"hookEventName", "PermissionRequest"}, {"decision", QJsonObject{{"behavior", "deny"}, {"message", "Denied from the PhoneBox panel."}}}}}};

    return {};
}

QString ClaudeHook::detail(const QString &tool, const QJsonObject &toolInput)
{
    if (toolInput.isEmpty())
        return {};

    // Claude Code llama al archivo `file_path` (`notebook_path` en un cuaderno) y Pi lo llama `path`.
    QString file = toolInput.value(QStringLiteral("file_path")).toString();

    if (file.isEmpty())
        file = toolInput.value(QStringLiteral("notebook_path")).toString();

    if (file.isEmpty())
        file = toolInput.value(QStringLiteral("path")).toString();

    QString text;
    bool known = true;

    if (tool == QLatin1String("Bash"))
        text = toolInput.value(QStringLiteral("command")).toString();
    else if (tool == QLatin1String("Edit") || tool == QLatin1String("MultiEdit") || tool == QLatin1String("Read") || tool == QLatin1String("NotebookEdit"))
        text = file;
    else if (tool == QLatin1String("Write"))
        text = file.isEmpty() ? QString() : file + QStringLiteral("\n\n") + head(toolInput.value(QStringLiteral("content")).toString(), 12);
    else if (tool == QLatin1String("WebFetch"))
        text = toolInput.value(QStringLiteral("url")).toString();
    else if (tool == QLatin1String("WebSearch"))
        text = toolInput.value(QStringLiteral("query")).toString();
    else
        known = false;

    if ((tool == QLatin1String("Edit") || tool == QLatin1String("MultiEdit")) && !text.isEmpty() && !newText(toolInput).isEmpty())
        text += QStringLiteral("\n\n") + head(newText(toolInput), 12);

    if (!known || text.isEmpty())
        text = QString::fromUtf8(QJsonDocument(toolInput).toJson(QJsonDocument::Indented));

    return text.size() > 3000 ? text.left(3000) + QStringLiteral("…") : text;
}

bool ClaudeHook::installed(const QString &path, const QString &endpoint)
{
    QFile file(path);

    if (!file.open(QIODevice::ReadOnly))
        return false;

    const QJsonDocument document = LooseJson::parse(file.readAll());

    if (!document.isObject())
        return false;

    const QJsonObject hooks = document.object().value(QStringLiteral("hooks")).toObject();

    if (!has(hooks, QStringLiteral("PermissionRequest"), endpoint))
        return false;

    if (endpoint != QLatin1String(Endpoint))
        return true;

    // Un evento del usuario con otra forma (no es una lista) se respeta y cuenta como puesto; uno ausente o con una lista sin el nuestro, no: así los ajustes
    // ofrecen instalar otra vez, que agrega los ganchos que faltan.
    const auto covered = [&hooks](const QString &event, const QString &ours) {
        const QJsonValue value = hooks.value(event);

        return (!value.isUndefined() && !value.isArray()) || has(hooks, event, ours);
    };

    for (const char *event : {"PostToolUse", "Stop", "UserPromptSubmit"})
        if (!covered(QLatin1String(event), QLatin1String(ContinuedEndpoint)))
            return false;

    return covered(QStringLiteral("Stop"), QLatin1String(StopEndpoint));
}

bool ClaudeHook::isHighRisk(const QString &tool)
{
    static const QStringList readOnly = {"Read", "Glob", "Grep", "LS", "WebFetch", "WebSearch", "TodoWrite", "AskUserQuestion"};

    return !readOnly.contains(tool);
}

bool ClaudeHook::isOurs(const QJsonValue &hook, const QString &endpoint)
{
    const QString cmd = hook.toObject().value(QStringLiteral("command")).toString();
    const QString host = QStringLiteral("127.0.0.1:");

    for (qsizetype pos = cmd.indexOf(host); pos >= 0; pos = cmd.indexOf(host, pos + host.size()))
    {
        qsizetype i = pos + host.size();
        const qsizetype digits = i;

        while (i < cmd.size() && cmd[i].isDigit())
            ++i;

        // El endpoint debe terminar ahí: `/api/hooks/claude/permission-audit` es el gancho de otro.
        if (i > digits && cmd.mid(i).startsWith(endpoint))
        {
            const qsizetype end = i + endpoint.size();

            if (end == cmd.size() || !(cmd[end].isLetterOrNumber() || QStringLiteral("-_./~%").contains(cmd[end])))
                return true;
        }
    }

    return false;
}

QString ClaudeHook::permission(const QJsonObject &input, const Settings &settings, Environment &environment, Output output)
{
    if (!settings.phoneApprovals)
    {
        PHONEBOX_INFO() << "permiso de Claude Code dejado al equipo: «Preguntar en el teléfono» está apagado";
        output({});

        return {};
    }

    if (settings.onlyWhenAway && environment.idleSeconds() < 60)
    {
        PHONEBOX_INFO() << "permiso de Claude Code dejado al equipo: el equipo está en uso («Solo si estoy lejos»)";
        output({});

        return {};
    }

    const QJsonObject toolInput = input.value(QStringLiteral("tool_input")).toObject();

    // Una pregunta de Claude Code con una forma clara se contesta en el teléfono, y la respuesta vuelve como `updatedInput.answers`. Va por su propio camino:
    // un texto escrito como «deny» nunca se lee como una decisión.
    if (settings.answerQuestions && input.value(QStringLiteral("tool_name")).toString() == QLatin1String("AskUserQuestion"))
    {
        const std::optional<Question> question = answerableQuestion(toolInput);

        if (!question)
        {
            PHONEBOX_INFO() << "pregunta de Claude Code mostrada como texto: no es una pregunta de opción única de la forma conocida";
        }
        else if (environment.phoneConnected())
        {
            ApprovalStore::Approval approval;

            card(input, settings, approval);
            approval.custom = settings.typedAnswers;
            approval.options = question->options;

            return environment.approvals.ask(approval, [output, toolInput, question](const QString &answer) {
                if (answer.isEmpty())
                {
                    output({});

                    return;
                }

                QJsonObject updated = toolInput;

                updated[QStringLiteral("answers")] = QJsonObject{{question->text, answer}};
                output(QJsonObject{{"hookSpecificOutput", QJsonObject{{"hookEventName", "PermissionRequest"}, {"decision", QJsonObject{{"behavior", "allow"}, {"updatedInput", updated}}}}}});
            });
        }
    }

    return decide(input, settings, environment, QStringLiteral("Claude Code"), -1, [output](const QString &decision) { output(decisionOutput(decision)); });
}

QString ClaudeHook::permissionFor(const QString &source, bool enabled, const QJsonObject &input, const Settings &settings, Environment &environment, Output output)
{
    if (!enabled)
    {
        PHONEBOX_INFO() << QStringLiteral("permiso de %1 dejado al equipo: «Preguntar en el teléfono» está apagado").arg(source);
        output({});

        return {};
    }

    if (settings.onlyWhenAway && environment.idleSeconds() < 60)
    {
        PHONEBOX_INFO() << QStringLiteral("permiso de %1 dejado al equipo: el equipo está en uso («Solo si estoy lejos»)").arg(source);
        output({});

        return {};
    }

    return decide(input, settings, environment, source, -1, [output](const QString &decision) { output(decisionOutput(decision)); });
}

QString ClaudeHook::questionDetail(const QJsonObject &toolInput)
{
    QString text;

    for (const QJsonValue &value : toolInput.value(QStringLiteral("questions")).toArray())
    {
        const QJsonObject question = value.toObject();

        if (question.isEmpty())
            continue;

        if (!text.isEmpty())
            text += QStringLiteral("\n\n");

        const QString header = question.value(QStringLiteral("header")).toString();

        text += (header.isEmpty() ? QString() : header + QStringLiteral(": ")) + question.value(QStringLiteral("question")).toString();

        if (question.value(QStringLiteral("multiSelect")).toBool())
            text += QStringLiteral("  (more than one can be picked)");

        for (const QJsonValue &option : question.value(QStringLiteral("options")).toArray())
        {
            const QString label = option.toObject().value(QStringLiteral("label")).toString();
            const QString description = option.toObject().value(QStringLiteral("description")).toString();

            if (!label.isEmpty())
                text += QStringLiteral("\n  • ") + label + (description.isEmpty() ? QString() : QStringLiteral(" — ") + description);
        }
    }

    if (text.isEmpty())
        text = QStringLiteral("Claude is asking something; answer it in the terminal on your PC.");

    return text.size() > MaxQuestionDetail ? text.left(MaxQuestionDetail) + QStringLiteral("…") : text;
}

ClaudeHook::Settings ClaudeHook::settingsFrom(const QJsonObject &config)
{
    const QJsonObject claude = config.value(QStringLiteral("claude")).toObject();
    Settings settings;

    settings.answerQuestions = claude.value(QStringLiteral("answerQuestions")).toBool(false);
    settings.cursorApprovals = config.value(QStringLiteral("cursor")).toObject().value(QStringLiteral("phoneApprovals")).toBool(false);
    settings.gentleShellApprovals = config.value(QStringLiteral("gentleShell")).toObject().value(QStringLiteral("phoneApprovals")).toBool(false);
    settings.piApprovals = config.value(QStringLiteral("pi")).toObject().value(QStringLiteral("phoneApprovals")).toBool(false);
    settings.typedAnswers = claude.value(QStringLiteral("typedAnswers")).toBool(false);
    settings.workBuddyApprovals = config.value(QStringLiteral("workBuddy")).toObject().value(QStringLiteral("phoneApprovals")).toBool(false);
    settings.onlyWhenAway = claude.value(QStringLiteral("onlyWhenAway")).toBool(false);
    settings.phoneApprovals = claude.value(QStringLiteral("phoneApprovals")).toBool(true);
    settings.replyOnStop = claude.value(QStringLiteral("replyOnStop")).toBool(false);
    settings.shareConversation = claude.value(QStringLiteral("shareConversation")).toBool(false);
    settings.timeoutSec = claude.value(QStringLiteral("timeoutSec")).toInt(90);

    return settings;
}

QString ClaudeHook::settingsPath() { return QDir::homePath() + QStringLiteral("/.claude/settings.json"); }

QString ClaudeHook::stop(const QJsonObject &input, const Settings &settings, Environment &environment, Output output)
{
    const QString sessionId = input.value(QStringLiteral("session_id")).toString();

    if (!settings.replyOnStop || sessionId.isEmpty() || !environment.phoneConnected() || (settings.onlyWhenAway && environment.idleSeconds() < 60))
    {
        output({});

        return {};
    }

    const QString cwd = input.value(QStringLiteral("cwd")).toString().trimmed();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    // La última respuesta de Claude es el texto que protege «Mostrar la conversación»: solo va al teléfono con ese ajuste.
    const QString last = settings.shareConversation ? input.value(QStringLiteral("last_assistant_message")).toString().trimmed() : QString();
    ApprovalStore::Approval approval;

    approval.createdAt = now;
    approval.custom = true;
    approval.cwd = cwd.size() <= 1000 ? cwd : QStringLiteral("…") + cwd.right(999);
    approval.detail = last.isEmpty() ? QStringLiteral("Claude Code finished its turn. Type what it should do next, or let this card go.") : (last.size() > 3000 ? last.left(3000) + QStringLiteral("…") : last);
    approval.expiresAt = now + qBound(10, settings.timeoutSec, 3600) * 1000LL;
    approval.id = ApprovalStore::newId();
    approval.kind = QStringLiteral("question");
    approval.project = projectName(cwd);
    approval.reply = true;
    approval.session = sessionId;
    approval.source = Source;
    approval.tool = QLatin1String(ReplyTitle);

    return environment.approvals.ask(approval, [output](const QString &answer)
    {
        // «Hecho» termina la tarjeta sin respuesta alguna: cualquier texto aquí es una respuesta, aunque diga «skip».
        if (answer.isEmpty())
            output({});
        else
            output(QJsonObject{{"decision", "block"}, {"reason", answer}});
    });
}

QString ClaudeHook::toolTitle(const QString &tool)
{
    if (tool == QLatin1String("Bash"))
        return QStringLiteral("Run a command");

    if (tool == QLatin1String("Edit") || tool == QLatin1String("MultiEdit"))
        return QStringLiteral("Edit a file");

    if (tool == QLatin1String("Write"))
        return QStringLiteral("Write a file");

    if (tool == QLatin1String("NotebookEdit"))
        return QStringLiteral("Edit a notebook");

    if (tool == QLatin1String("WebFetch"))
        return QStringLiteral("Fetch a web page");

    if (tool == QLatin1String("WebSearch"))
        return QStringLiteral("Search the web");

    if (tool == QLatin1String("Read"))
        return QStringLiteral("Read a file");

    if (tool == QLatin1String("AskUserQuestion"))
        return QStringLiteral("Claude has a question");

    if (tool.startsWith(QLatin1String("mcp__")))
    {
        QString name = tool.mid(5);

        return QStringLiteral("Use ") + name.replace(QLatin1String("__"), QStringLiteral(" › "));
    }

    return QStringLiteral("Use ") + tool;
}
