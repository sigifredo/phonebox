

// own
#include <SessionMonitor.hpp>

// qt
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

#define CLASS_NAME "SessionMonitor"

namespace
{
    constexpr int CodexWindowHours = 3;
    constexpr qint64 MaxCodexMetaBytes = 4LL * 1024 * 1024;
    constexpr qint64 TailBytes = 2LL * 1024 * 1024;
    constexpr int MaxTitleChars = 200;

    std::optional<qint64> number(const QJsonObject &object, const char *key)
    {
        const QJsonValue value = object.value(QLatin1String(key));

        return value.isDouble() ? std::optional<qint64>(static_cast<qint64>(value.toDouble())) : std::nullopt;
    }

    QString lastSegment(QString path)
    {
        while (path.endsWith(QLatin1Char('/')) || path.endsWith(QLatin1Char('\\')))
            path.chop(1);

        return path.section(QRegularExpression(QStringLiteral("[/\\\\]")), -1);
    }

    QString cleanTitle(const QString &title)
    {
        const QString trimmed = title.trimmed();

        return trimmed.size() > MaxTitleChars ? trimmed.left(MaxTitleChars) : trimmed;
    }

    QJsonValue optional(const std::optional<qint64> &value) { return value ? QJsonValue(static_cast<double>(*value)) : QJsonValue(QJsonValue::Null); }

    QJsonValue optional(const std::optional<QString> &value) { return value ? QJsonValue(*value) : QJsonValue(QJsonValue::Null); }

    /// @brief Lo que sigue al último salto de línea completo de @p path (o todo el archivo si es corto): las líneas del final.
    QList<QByteArray> tailLines(const QString &path, qint64 bytes)
    {
        QFile file(path);

        if (!file.open(QIODevice::ReadOnly))
            return {};

        const qint64 start = qMax<qint64>(0, file.size() - bytes);

        file.seek(start);

        QList<QByteArray> lines = file.readAll().split('\n');

        // Tras un salto, la primera línea está cortada.
        if (start > 0 && !lines.isEmpty())
            lines.removeFirst();

        return lines;
    }
} // namespace

SessionMonitor::SessionMonitor(std::function<QJsonObject()> config, QObject *parent)
    : QObject(parent)
    , config_(std::move(config))
{
    timer_.setInterval(2000);

    connect(&timer_, &QTimer::timeout, this, &SessionMonitor::refresh);

    timer_.start();
    refresh();
}

QString SessionMonitor::claudeTitle(const QString &claudeDir, const QString &cwd, const QString &sessionId)
{
    // Claude Code nombra la carpeta con el directorio de trabajo, cambiando todo lo que no es letra o cifra por «-».
    QString folder = cwd;

    folder.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9]")), QStringLiteral("-"));

    QString custom;
    QString ai;

    // El título se reescribe una y otra vez mientras sigue la conversación: basta el final del archivo.
    for (const QByteArray &line : tailLines(claudeDir + QStringLiteral("/projects/") + folder + QLatin1Char('/') + sessionId + QStringLiteral(".jsonl"), 512 * 1024))
    {
        const bool isCustom = line.contains("\"custom-title\"");

        if (!isCustom && !line.contains("\"ai-title\""))
            continue;

        const QJsonObject record = QJsonDocument::fromJson(line).object();
        const QString type = record.value(QStringLiteral("type")).toString();

        if (type == QLatin1String("custom-title") && !record.value(QStringLiteral("customTitle")).toString().trimmed().isEmpty())
            custom = cleanTitle(record.value(QStringLiteral("customTitle")).toString());
        else if (type == QLatin1String("ai-title") && !record.value(QStringLiteral("aiTitle")).toString().trimmed().isEmpty())
            ai = cleanTitle(record.value(QStringLiteral("aiTitle")).toString());
    }

    return custom.isEmpty() ? ai : custom;
}

SessionMonitor::Sources SessionMonitor::defaultSources()
{
    Sources sources;

    sources.claudeDir = QDir::homePath() + QStringLiteral("/.claude");
    sources.codexDir = QDir::homePath() + QStringLiteral("/.codex/sessions");
    sources.alive = [](qint64 pid, const QString &procStart) {
        QFile stat(QStringLiteral("/proc/%1/stat").arg(pid));

        if (!stat.open(QIODevice::ReadOnly))
            return false;

        // Una sesión que se mató deja su archivo, y el sistema puede dar su pid a otro programa: con `procStart` (los ticks de arranque de /proc) se distinguen.
        if (procStart.isEmpty())
            return true;

        const QByteArray text = stat.readAll();
        // El nombre del programa va entre paréntesis y puede llevar espacios: los campos siguen tras el último «)».
        const QList<QByteArray> fields = text.mid(text.lastIndexOf(')') + 2).split(' ');

        // El campo 22 (starttime) es el 20.º tras el estado, que es el primero de esta lista.
        return fields.size() > 19 && fields.at(19) == procStart.toUtf8();
    };

    return sources;
}

bool SessionMonitor::isClaudeMemObserver(const QString &cwd)
{
    QString text = cwd;

    text.replace(QLatin1Char('\\'), QLatin1Char('/'));

    while (text.endsWith(QLatin1Char('/')))
        text.chop(1);

    return (text + QLatin1Char('/')).contains(QStringLiteral("/.claude-mem/observer-sessions/"), Qt::CaseInsensitive);
}

bool SessionMonitor::isCodexBarProbe(const QString &cwd)
{
    QString text = cwd;

    text.replace(QLatin1Char('\\'), QLatin1Char('/'));

    while (text.endsWith(QLatin1Char('/')))
        text.chop(1);

    return text.endsWith(QStringLiteral("/CodexBar/ClaudeProbe"), Qt::CaseInsensitive);
}

QList<SessionMonitor::Session> SessionMonitor::readClaude(const Sources &sources, bool titles)
{
    QList<Session> rows;
    const QDir dir(sources.claudeDir + QStringLiteral("/sessions"));

    for (const QFileInfo &info : dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files))
    {
        QFile file(info.absoluteFilePath());

        if (!file.open(QIODevice::ReadOnly))
            continue;

        const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
        const qint64 pid = static_cast<qint64>(root.value(QStringLiteral("pid")).toDouble());

        // El archivo se estaba escribiendo: se reintenta en la siguiente pasada.
        if (pid == 0 || !sources.alive(pid, root.value(QStringLiteral("procStart")).toString()))
            continue;

        const QString cwd = root.value(QStringLiteral("cwd")).toString();

        if (isCodexBarProbe(cwd) || isClaudeMemObserver(cwd))
            continue;

        Session row;
        const QString project = lastSegment(cwd);
        const QString name = root.value(QStringLiteral("name")).toString(project);
        const QString sessionId = root.value(QStringLiteral("sessionId")).toString();

        row.id = QStringLiteral("claude:") + (sessionId.isEmpty() ? QString::number(pid) : sessionId);
        row.name = name;
        row.pid = pid;
        row.project = project;
        row.since = number(root, "statusUpdatedAt").value_or(number(root, "updatedAt").value_or(0));
        row.startedAt = number(root, "startedAt").value_or(0);
        row.status = root.value(QStringLiteral("status")).toString(QStringLiteral("idle"));
        row.tool = QStringLiteral("claude");

        if (root.value(QStringLiteral("waitingFor")).isString())
            row.waitingFor = root.value(QStringLiteral("waitingFor")).toString();

        if (titles)
        {
            const bool fromName = root.value(QStringLiteral("nameSource")).toString() != QLatin1String("derived") && root.contains(QStringLiteral("name"));
            const QString title = cleanTitle(fromName ? name : (sessionId.isEmpty() ? QString() : claudeTitle(sources.claudeDir, cwd, sessionId)));

            if (!title.isEmpty() && title != project)
                row.title = title;
        }

        rows.append(row);
    }

    return rows;
}

QList<SessionMonitor::Session> SessionMonitor::readCodex(const Sources &sources)
{
    QList<Session> rows;
    const QDateTime cutoff = QDateTime::currentDateTimeUtc().addSecs(-CodexWindowHours * 3600);
    QSet<QString> active;

    // Una sesión reanudada sigue escribiendo en su carpeta original, aunque pasen meses.
    QDirIterator walk(sources.codexDir, {QStringLiteral("rollout-*.jsonl")}, QDir::Files, QDirIterator::Subdirectories);

    while (walk.hasNext())
    {
        walk.next();

        const QFileInfo info = walk.fileInfo();

        if (info.lastModified().toUTC() <= cutoff)
            continue;

        const QString path = info.absoluteFilePath();

        active.insert(path);

        CodexEntry &entry = codex_[path];
        const bool changed = entry.length != info.size() || entry.written != info.lastModified();

        if (changed)
        {
            // Los metadatos (el directorio de trabajo y si es una revisión interna) están en el primer registro.
            if (entry.cwd.isEmpty() || entry.autoReview)
            {
                QFile file(path);

                if (file.open(QIODevice::ReadOnly))
                {
                    QByteArray first = file.readLine(MaxCodexMetaBytes);
                    const QJsonObject payload = QJsonDocument::fromJson(first).object().value(QStringLiteral("payload")).toObject();

                    entry.cwd = payload.value(QStringLiteral("cwd")).toString();
                    entry.autoReview = payload.value(QStringLiteral("thread_source")).toString() == QLatin1String("guardian_review") || payload.value(QStringLiteral("source")).toObject().value(QStringLiteral("subagent")).toObject().value(QStringLiteral("other")).toString() == QLatin1String("guardian");
                }
            }

            if (!entry.autoReview)
            {
                CodexDetails details;
                QSet<QString> completedTurns;
                QString activeTurn;

                for (const QByteArray &line : tailLines(path, TailBytes))
                {
                    if (!line.contains("\"event_msg\"") && !line.contains("\"turn_context\"") && !line.contains("\"custom_tool_call\"") && !line.contains("\"function_call\""))
                        continue;

                    const QJsonObject root = QJsonDocument::fromJson(line).object();
                    const QJsonObject payload = root.value(QStringLiteral("payload")).toObject();

                    if (payload.isEmpty())
                        continue;

                    const QString type = root.value(QStringLiteral("type")).toString();
                    const QString eventType = payload.value(QStringLiteral("type")).toString();
                    const QDateTime stamp = QDateTime::fromString(root.value(QStringLiteral("timestamp")).toString(), Qt::ISODateWithMs);
                    const std::optional<qint64> ts = stamp.isValid() ? std::optional<qint64>(stamp.toMSecsSinceEpoch()) : std::nullopt;

                    if (type == QLatin1String("event_msg"))
                    {
                        if (eventType != QLatin1String("token_count"))
                            details.lastActivityAt = ts;

                        if (eventType == QLatin1String("token_count") && payload.value(QStringLiteral("info")).isObject())
                        {
                            const QJsonObject info = payload.value(QStringLiteral("info")).toObject();
                            const QJsonObject total = info.value(QStringLiteral("total_token_usage")).toObject();
                            const QJsonObject last = info.value(QStringLiteral("last_token_usage")).toObject();

                            details.totalTokens = number(total, "total_tokens").has_value() ? number(total, "total_tokens") : details.totalTokens;
                            details.inputTokens = number(total, "input_tokens").has_value() ? number(total, "input_tokens") : details.inputTokens;
                            details.outputTokens = number(total, "output_tokens").has_value() ? number(total, "output_tokens") : details.outputTokens;
                            details.cachedInputTokens = number(total, "cached_input_tokens").has_value() ? number(total, "cached_input_tokens") : details.cachedInputTokens;
                            details.reasoningTokens = number(total, "reasoning_output_tokens").has_value() ? number(total, "reasoning_output_tokens") : details.reasoningTokens;
                            details.lastInputTokens = number(last, "input_tokens").has_value() ? number(last, "input_tokens") : details.lastInputTokens;
                            details.contextWindow = number(info, "model_context_window").has_value() ? number(info, "model_context_window") : details.contextWindow;
                        }

                        if (eventType == QLatin1String("task_started") || eventType == QLatin1String("task_complete") || eventType == QLatin1String("turn_aborted"))
                        {
                            const QString turn = payload.value(QStringLiteral("turn_id")).toString();

                            if (eventType == QLatin1String("task_started"))
                            {
                                details.lifecycle = eventType;
                                activeTurn = turn;
                                details.turnStartedAt = ts;

                                continue;
                            }

                            const bool failed = eventType == QLatin1String("task_complete") && payload.contains(QStringLiteral("error")) && !payload.value(QStringLiteral("error")).isNull();
                            // Un gancho `Stop` puede completar un turno anterior cuando el siguiente ya empezó: se anota su fin sin cambiar el turno que describe la fila.
                            const bool current = turn.isEmpty() || activeTurn.isEmpty() || turn == activeTurn;

                            if (eventType == QLatin1String("task_complete") && !failed && ts && *ts > details.completedAt && (turn.isEmpty() ? details.lifecycle != QLatin1String("task_complete") : !completedTurns.contains(turn)))
                            {
                                details.completedAt = *ts;

                                if (!turn.isEmpty())
                                    completedTurns.insert(turn);
                            }

                            if (current)
                                details.lifecycle = failed ? QStringLiteral("task_failed") : eventType;
                        }
                    }
                    else if (type == QLatin1String("turn_context"))
                    {
                        if (payload.value(QStringLiteral("model")).isString())
                            details.model = payload.value(QStringLiteral("model")).toString();

                        if (payload.value(QStringLiteral("effort")).isString())
                            details.effort = payload.value(QStringLiteral("effort")).toString();
                    }
                    else if (type == QLatin1String("response_item") && (eventType == QLatin1String("function_call") || eventType == QLatin1String("custom_tool_call")) && payload.value(QStringLiteral("name")).isString())
                    {
                        details.lastTool = payload.value(QStringLiteral("name")).toString();
                    }
                }

                entry.details = details;
            }

            entry.length = info.size();
            entry.written = info.lastModified();
        }

        // Las revisiones internas de aprobación tienen sus propios eventos y no son trabajo del usuario.
        if (entry.autoReview || entry.cwd.isEmpty())
            continue;

        const CodexDetails &details = entry.details;
        const qint64 age = QDateTime::currentDateTimeUtc().toMSecsSinceEpoch() - info.lastModified().toMSecsSinceEpoch();
        const QString project = lastSegment(entry.cwd);
        const QString fileName = info.fileName();
        const QString id = fileName.size() > 8 ? fileName.mid(fileName.size() - 14, 8) : fileName;
        Session row;

        row.cachedInputTokens = details.cachedInputTokens;
        row.codexCompletedAt = details.completedAt > 0 ? std::optional<qint64>(details.completedAt) : std::nullopt;
        row.contextWindow = details.contextWindow;
        row.effort = details.effort;
        row.id = QStringLiteral("codex:") + fileName;
        row.inputTokens = details.inputTokens;
        row.lastInputTokens = details.lastInputTokens;
        row.lastTool = details.lastTool;
        row.model = details.model;
        row.name = QStringLiteral("%1-%2").arg(project.toLower(), id.left(4));
        row.outputTokens = details.outputTokens;
        row.project = project;
        row.reasoningTokens = details.reasoningTokens;
        row.since = details.lastActivityAt.value_or(info.lastModified().toMSecsSinceEpoch());
        row.startedAt = info.birthTime().isValid() ? info.birthTime().toMSecsSinceEpoch() : info.lastModified().toMSecsSinceEpoch();
        row.status = details.lifecycle == QLatin1String("task_started") && age < 3 * 60 * 1000 ? QStringLiteral("busy") : QStringLiteral("idle");
        row.tool = QStringLiteral("codex");
        row.totalTokens = details.totalTokens;
        row.turnStartedAt = details.turnStartedAt;

        if (details.lifecycle == QLatin1String("task_complete"))
            row.outcome = QStringLiteral("completed");
        else if (details.lifecycle == QLatin1String("task_failed"))
            row.outcome = QStringLiteral("failed");
        else if (details.lifecycle == QLatin1String("turn_aborted"))
            row.outcome = QStringLiteral("aborted");

        rows.append(row);
    }

    for (auto it = codex_.begin(); it != codex_.end();)
        it = active.contains(it.key()) ? std::next(it) : codex_.erase(it);

    return rows;
}

void SessionMonitor::setSessions(const QList<Session> &sessions) { sessions_ = sessions; }

QList<SessionMonitor::Session> SessionMonitor::snapshot() const { return sessions_; }

QJsonObject SessionMonitor::toJson(const Session &session)
{
    return QJsonObject{
        {"id", session.id},
        {"tool", session.tool},
        {"name", session.name},
        {"project", session.project},
        {"status", session.status},
        {"waitingFor", optional(session.waitingFor)},
        {"since", static_cast<double>(session.since)},
        {"startedAt", static_cast<double>(session.startedAt)},
        {"pid", optional(session.pid)},
        {"model", optional(session.model)},
        {"effort", optional(session.effort)},
        {"totalTokens", optional(session.totalTokens)},
        {"inputTokens", optional(session.inputTokens)},
        {"outputTokens", optional(session.outputTokens)},
        {"cachedInputTokens", optional(session.cachedInputTokens)},
        {"reasoningTokens", optional(session.reasoningTokens)},
        {"lastInputTokens", optional(session.lastInputTokens)},
        {"contextWindow", optional(session.contextWindow)},
        {"turnStartedAt", optional(session.turnStartedAt)},
        {"outcome", optional(session.outcome)},
        {"lastTool", optional(session.lastTool)},
        {"title", optional(session.title)},
        {"heartbeat", QJsonValue(QJsonValue::Null)},
        {"recent", QJsonValue(QJsonValue::Null)},
        {"codexCompletedAt", optional(session.codexCompletedAt)},
        {"untitledName", QJsonValue(QJsonValue::Null)},
    };
}

QJsonObject SessionMonitor::workJson(bool workBuddyInstalled, const QJsonObject &config) const
{
    QJsonArray rows;

    for (const Session &session : snapshot())
        rows.append(toJson(session));

    const QJsonObject workBuddy = config.value(QStringLiteral("workBuddy")).toObject();

    return QJsonObject{
        {"sessions", rows},
        {"github", QJsonValue(QJsonValue::Null)},
        {"workbuddy", QJsonObject{{"installed", workBuddyInstalled}, {"approvals", workBuddy.value(QStringLiteral("phoneApprovals")).toBool(false)}, {"sessions", workBuddy.value(QStringLiteral("sessions")).toBool(false)}, {"progressDetail", workBuddy.value(QStringLiteral("progressDetail")).toString(QStringLiteral("off")).toLower()}, {"usage", QJsonValue(QJsonValue::Null)}}},
        {"progress", QJsonObject()},
        {"changes", QJsonObject()},
    };
}

void SessionMonitor::refresh()
{
    const Sources sources = defaultSources();
    const QJsonObject config = config_();
    QList<Session> rows = readClaude(sources, config.value(QStringLiteral("claude")).toObject().value(QStringLiteral("shareSessionTitles")).toBool(false));

    rows.append(readCodex(sources));
    sessions_ = rows;
}
