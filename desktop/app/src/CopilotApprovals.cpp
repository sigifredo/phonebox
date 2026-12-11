

// own
#include <CopilotApprovals.hpp>

// qt
#include <algorithm>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

#define CLASS_NAME "CopilotApprovals"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"

namespace
{
    constexpr qint64 RetentionMs = 3600LL * 1000;

    qint64 now() { return QDateTime::currentMSecsSinceEpoch(); }

    QString text(const QJsonObject &object, const char *key) { return object.value(QLatin1String(key)).toString(); }
} // namespace

CopilotApprovals::CopilotApprovals(std::function<ClaudeHook::Settings()> settings, ClaudeHook::Environment environment, QObject *parent)
    : QObject(parent)
    , environment_(std::move(environment))
    , settings_(std::move(settings))
{
    timer_.setInterval(500);

    connect(&timer_, &QTimer::timeout, this, &CopilotApprovals::sweep);

    timer_.start();
}

bool CopilotApprovals::cancel(const QString &id, const QString &session)
{
    const QString key = id.toLower();
    const auto found = entries_.find(key);

    if (found == entries_.end() || found->session != session)
        return false;

    if (found->status == QLatin1String("pending"))
    {
        found->cancelled = true;
        // La tarjeta se va y su respuesta (vacía) cierra la solicitud como cancelada.
        finish(key, QStringLiteral("denied"), QStringLiteral("denied"), QStringLiteral("cancelled"));
        environment_.approvals.cancel(found->approvalId);
    }

    return true;
}

std::pair<int, QJsonObject> CopilotApprovals::create(const QByteArray &body)
{
    prune();

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(body, &error);

    if (body.size() > MaxBody || error.error != QJsonParseError::NoError)
        return {400, QJsonObject{{"error", "the body must be JSON of at most 64 KB"}}};

    if (!document.isObject())
        return {400, QJsonObject{{"error", "the body must be a JSON object"}}};

    const QJsonObject input = document.object();
    // El id es el manejador secreto del puente sobre su solicitud: un UUID aleatorio, nunca un valor adivinable.
    const QString id = text(input, "request_id").toLower();

    if (!QRegularExpression(QStringLiteral("^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$")).match(id).hasMatch())
        return {400, QJsonObject{{"error", "request_id must be a UUID"}}};

    const QString tool = text(input, "tool_name").trimmed();

    if (tool.isEmpty() || tool.size() > 100)
        return {400, QJsonObject{{"error", "tool_name is missing or too long"}}};

    const QString session = text(input, "session_id");
    const QString cwd = text(input, "cwd").trimmed();

    if (session.size() > 200 || cwd.size() > 1000)
        return {400, QJsonObject{{"error", "session_id or cwd is too long"}}};

    QJsonObject args;

    if (input.value(QStringLiteral("tool_args")).isObject())
        args = input.value(QStringLiteral("tool_args")).toObject();
    else if (!input.value(QStringLiteral("tool_args")).isNull() && !input.value(QStringLiteral("tool_args")).isUndefined())
        return {400, QJsonObject{{"error", "tool_args must be an object"}}};

    const int timeout = input.value(QStringLiteral("timeout_sec")).isDouble() ? qBound(10, input.value(QStringLiteral("timeout_sec")).toInt(), 300) : DefaultTimeoutSec;

    if (entries_.contains(id))
        return {409, QJsonObject{{"error", "this request_id is already used"}}};

    const int pending = static_cast<int>(std::count_if(entries_.begin(), entries_.end(), [](const Entry &entry) { return entry.status == QLatin1String("pending"); }));

    if (pending >= MaxPending)
        return {429, QJsonObject{{"error", "too many requests are waiting"}}};

    // Hay lugar: se desaloja la terminada más antigua si hace falta.
    while (entries_.size() > MaxEntries - 1)
    {
        QString oldest;
        qint64 oldestAt = std::numeric_limits<qint64>::max();

        for (auto it = entries_.begin(); it != entries_.end(); ++it)
            if (it->status != QLatin1String("pending") && it->decidedAt < oldestAt)
            {
                oldest = it.key();
                oldestAt = it->decidedAt;
            }

        if (oldest.isEmpty())
            break;

        entries_.remove(oldest);
    }

    Entry entry;
    const qint64 at = now();

    // El plazo es el reloj de este agente, nunca el del puente.
    entry.createdAt = at;
    entry.expiresAt = at + timeout * 1000LL;
    entry.lastPoll = at;
    entry.session = session;
    entry.tool = tool;
    entries_.insert(id, entry);

    const ClaudeHook::Settings settings = settings_();

    // «Omitida» no es una aprobación: el puente no imprime nada y Copilot CLI pregunta en su ventana, como los demás agentes con el teléfono apagado, ausente o con
    // el usuario en el equipo.
    if (!settings.phoneApprovals)
    {
        PHONEBOX_INFO() << "solicitud de Copilot CLI dejada al equipo: «Preguntar en el teléfono» está apagado";
        finish(id, QStringLiteral("skipped"), {}, QStringLiteral("disabled"));
    }
    else if (settings.onlyWhenAway && environment_.idleSeconds() < 60)
    {
        finish(id, QStringLiteral("skipped"), {}, QStringLiteral("computer_in_use"));
    }
    else if (!environment_.phoneConnected())
    {
        finish(id, QStringLiteral("skipped"), {}, QStringLiteral("no_phone"));
    }
    else
    {
        const QString approvalId = ClaudeHook::decide(toPermissionRequest(tool, args, cwd, session), settings, environment_, QLatin1String(Source), timeout, [this, id](const QString &decision) {
            const auto found = entries_.constFind(id);

            if (found == entries_.constEnd())
                return;

            if (decision == QLatin1String("allow") || decision == QLatin1String("always"))
                finish(id, QStringLiteral("approved"), QStringLiteral("approved"), {});
            else if (decision == QLatin1String("deny"))
                finish(id, QStringLiteral("denied"), QStringLiteral("denied"), {});
            else if (found->cancelled)
                finish(id, QStringLiteral("denied"), QStringLiteral("denied"), QStringLiteral("cancelled"));
            else
                finish(id, QStringLiteral("expired"), {}, QStringLiteral("timeout"));
        });

        if (const auto found = entries_.find(id); found != entries_.end())
            found->approvalId = approvalId;
    }

    return {200, status(id, entries_.value(id))};
}

QJsonObject CopilotApprovals::get(const QString &id, const QString &session)
{
    const auto found = entries_.find(id.toLower());

    if (found == entries_.end() || found->session != session)
        return {};

    found->lastPoll = now();

    return status(id.toLower(), *found);
}

QJsonObject CopilotApprovals::history() const
{
    QList<std::pair<QString, Entry>> done;

    for (auto it = entries_.begin(); it != entries_.end(); ++it)
        if (it->status != QLatin1String("pending"))
            done.append({it.key(), *it});

    std::sort(done.begin(), done.end(), [](const auto &a, const auto &b) { return a.second.decidedAt > b.second.decidedAt; });

    QJsonArray items;

    for (int i = 0; i < qMin<qsizetype>(50, done.size()); ++i)
    {
        const Entry &e = done[i].second;

        items.append(QJsonObject{{"request_id", done[i].first},
                                 {"session_id", e.session},
                                 {"tool_name", e.tool},
                                 {"status", e.status},
                                 {"decision", e.decision.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(e.decision)},
                                 {"reason", e.reason.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(e.reason)},
                                 {"created_at", static_cast<double>(e.createdAt)},
                                 {"decided_at", static_cast<double>(e.decidedAt)}});
    }

    return QJsonObject{{"items", items}};
}

void CopilotApprovals::setStaleAfterMs(int ms) { staleAfterMs_ = ms; }

QJsonObject CopilotApprovals::toPermissionRequest(const QString &tool, const QJsonObject &args, const QString &cwd, const QString &session)
{
    const auto arg = [&args](const char *name) -> std::optional<QString> { return args.value(QLatin1String(name)).isString() ? std::optional<QString>(args.value(QLatin1String(name)).toString()) : std::nullopt; };
    const auto either = [&arg](const char *a, const char *b) { return arg(a).value_or(arg(b).value_or(QString())); };
    const QString lower = tool.toLower();
    QJsonObject input;
    QString name;

    if (lower == QLatin1String("bash") || lower == QLatin1String("powershell"))
    {
        name = QStringLiteral("Bash");
        input[QStringLiteral("command")] = arg("command").value_or(QString());

        if (arg("description"))
            input[QStringLiteral("description")] = *arg("description");
    }
    else if (lower == QLatin1String("edit") || lower == QLatin1String("str_replace_editor"))
    {
        name = QStringLiteral("Edit");
        input[QStringLiteral("file_path")] = either("path", "file_path");

        if (arg("new_str") || arg("new_string"))
            input[QStringLiteral("new_string")] = arg("new_str").value_or(arg("new_string").value_or(QString()));
    }
    else if (lower == QLatin1String("create"))
    {
        name = QStringLiteral("Write");
        input[QStringLiteral("file_path")] = either("path", "file_path");
        input[QStringLiteral("content")] = either("file_text", "content");
    }
    else if (lower == QLatin1String("view"))
    {
        name = QStringLiteral("Read");
        input[QStringLiteral("file_path")] = either("path", "file_path");
    }
    else if (lower == QLatin1String("web_fetch"))
    {
        name = QStringLiteral("WebFetch");
        input[QStringLiteral("url")] = arg("url").value_or(QString());
    }
    else
    {
        name = tool;
        input = args;
    }

    // Una solicitud que sale del entorno aislado se muestra como tal: Copilot CLI pide su propia confirmación de todos modos.
    if (args.value(QStringLiteral("requestSandboxBypass")).toBool())
        input[QStringLiteral("description")] = QStringLiteral("Asks to run outside the sandbox. ") + input.value(QStringLiteral("description")).toString();

    return QJsonObject{{"cwd", cwd}, {"session_id", session}, {"tool_name", name}, {"tool_input", input}};
}

void CopilotApprovals::finish(const QString &id, const QString &status, const QString &decision, const QString &reason)
{
    const auto found = entries_.find(id);

    // La primera transición gana: una solicitud terminada no cambia más.
    if (found == entries_.end() || found->status != QLatin1String("pending"))
        return;

    found->decidedAt = now();
    found->decision = decision;
    found->reason = reason;
    found->status = status;
    PHONEBOX_INFO() << QStringLiteral("aprobación de Copilot %1: %2%3").arg(id, status, reason.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(reason));
}

void CopilotApprovals::prune()
{
    const qint64 limit = now() - RetentionMs;

    for (auto it = entries_.begin(); it != entries_.end();)
        it = it->status != QLatin1String("pending") && it->decidedAt < limit ? entries_.erase(it) : std::next(it);
}

QJsonObject CopilotApprovals::status(const QString &id, const Entry &entry) const
{
    return QJsonObject{{"request_id", id},
                       {"status", entry.status},
                       {"decision", entry.decision.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(entry.decision)},
                       {"reason", entry.reason.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(entry.reason)},
                       {"expires_at", static_cast<double>(entry.expiresAt)}};
}

void CopilotApprovals::sweep()
{
    const qint64 at = now();
    QStringList abandoned;

    for (auto it = entries_.begin(); it != entries_.end(); ++it)
        if (it->status == QLatin1String("pending") && at - it->lastPoll > staleAfterMs_)
            abandoned.append(it.key());

    // Nadie consulta la solicitud: Copilot ya no espera, y su tarjeta se va con ella.
    for (const QString &id : abandoned)
        cancel(id, entries_.value(id).session);
}
