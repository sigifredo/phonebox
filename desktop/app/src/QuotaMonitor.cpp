

// own
#include <AppPaths.hpp>
#include <QuotaMonitor.hpp>

// qt
#include <algorithm>
#include <cmath>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>

#define CLASS_NAME "QuotaMonitor"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"
#define PHONEBOX_DEBUG() qDebug().noquote() << "[" CLASS_NAME "]"

namespace
{
    constexpr qint64 CacheMaxAgeMs = 7LL * 24 * 3600 * 1000;
    constexpr qint64 HealthyMs = 180000;
    constexpr qint64 OfflineRetryMs = 30000;
    constexpr int OfflineRetries = 3;
    constexpr qint64 RefusedRetryMs = 1800000;
    constexpr qint64 TokenMarginMs = 60000;
    constexpr qint64 TokenRecheckMs = 60000;
    constexpr qint64 UnrecognizedMs = 900000;

    const QString RefusedMessage = QStringLiteral("Anthropic did not accept the sign-in; it will refresh when Claude Code runs");

    std::optional<double> numberOf(const QJsonObject &object, const char *key)
    {
        const QJsonValue value = object.value(QLatin1String(key));

        return value.isDouble() && std::isfinite(value.toDouble()) ? std::optional<double>(value.toDouble()) : std::nullopt;
    }

    std::optional<qint64> iso(const QString &text)
    {
        const QDateTime date = QDateTime::fromString(text, Qt::ISODateWithMs);

        return date.isValid() ? std::optional<qint64>(date.toMSecsSinceEpoch()) : std::nullopt;
    }

    QString fingerprint(const QString &token) { return QString::fromLatin1(QCryptographicHash::hash(token.toUtf8(), QCryptographicHash::Sha256).toHex().left(16)); }

    QString money(double amount, const QString &currency)
    {
        const QString code = currency.toUpper();
        const QString symbol = code == QLatin1String("USD") ? QStringLiteral("$") : code == QLatin1String("EUR") ? QStringLiteral("€") : code == QLatin1String("GBP") ? QStringLiteral("£") : code + QLatin1Char(' ');

        return symbol + QString::number(amount, 'f', 2);
    }

    std::optional<std::pair<double, QString>> moneyValue(const QJsonObject &parent, const char *key)
    {
        const QJsonObject object = parent.value(QLatin1String(key)).toObject();

        if (!object.value(QStringLiteral("amount_minor")).isDouble())
            return std::nullopt;

        const int exponent = qBound(0, object.value(QStringLiteral("exponent")).toInt(2), 6);

        return std::make_pair(object.value(QStringLiteral("amount_minor")).toDouble() / std::pow(10.0, exponent), object.value(QStringLiteral("currency")).toString(QStringLiteral("USD")));
    }

    qint64 now()
    {
        return QDateTime::currentMSecsSinceEpoch();
    }

    QByteArray lastLineWith(const QString &path, const QByteArray &needle)
    {
        QFile file(path);

        if (!file.open(QIODevice::ReadOnly))
            return {};

        const qint64 length = qMin<qint64>(file.size(), 1 << 20);

        file.seek(file.size() - length);

        const QList<QByteArray> lines = file.readAll().split('\n');
        const int first = file.size() > length ? 1 : 0;

        for (int i = static_cast<int>(lines.size()) - 1; i >= first; --i)
            if (lines[i].contains(needle) && lines[i].contains("\"primary\"") && !QJsonDocument::fromJson(lines[i]).isNull())
                return lines[i];

        return {};
    }

    std::optional<QuotaMonitor::CodexUsage> codexUsage(const QString &path)
    {
        QFile file(path);

        if (!file.open(QIODevice::ReadOnly))
            return std::nullopt;

        const qint64 length = qMin<qint64>(file.size(), 1 << 20);

        file.seek(file.size() - length);

        const QList<QByteArray> lines = file.readAll().split('\n');
        const int first = file.size() > length ? 1 : 0;
        QuotaMonitor::CodexUsage usage;
        QJsonObject info;
        bool haveInfo = false;
        bool haveModel = false;

        usage.updatedAt = QFileInfo(path).lastModified().toMSecsSinceEpoch();

        for (int i = static_cast<int>(lines.size()) - 1; i >= first && !(haveInfo && haveModel); --i)
        {
            if (!lines[i].contains("\"token_count\"") && !lines[i].contains("\"turn_context\""))
                continue;

            const QJsonObject root = QJsonDocument::fromJson(lines[i]).object();
            const QJsonObject payload = root.value(QStringLiteral("payload")).toObject();

            if (!haveInfo && payload.value(QStringLiteral("type")).toString() == QLatin1String("token_count") && payload.value(QStringLiteral("info")).isObject())
            {
                info = payload.value(QStringLiteral("info")).toObject();
                haveInfo = true;

                if (const std::optional<qint64> at = iso(root.value(QStringLiteral("timestamp")).toString()))
                    usage.updatedAt = *at;
            }

            if (!haveModel && root.value(QStringLiteral("type")).toString() == QLatin1String("turn_context"))
            {
                usage.model = payload.value(QStringLiteral("model")).toString();
                usage.effort = payload.value(QStringLiteral("effort")).toString();
                haveModel = true;
            }
        }

        if (!haveInfo && !haveModel)
            return std::nullopt;

        const auto whole = [](const QJsonObject &object, const char *key) { return object.value(QLatin1String(key)).isDouble() ? std::optional<qint64>(static_cast<qint64>(object.value(QLatin1String(key)).toDouble())) : std::nullopt; };
        const QJsonObject total = info.value(QStringLiteral("total_token_usage")).toObject();
        const QJsonObject last = info.value(QStringLiteral("last_token_usage")).toObject();

        usage.contextWindow = whole(info, "model_context_window");
        usage.lastInput = whole(last, "input_tokens");
        usage.lastOutput = whole(last, "output_tokens");
        usage.totalCached = whole(total, "cached_input_tokens");
        usage.totalInput = whole(total, "input_tokens");
        usage.totalOutput = whole(total, "output_tokens");
        usage.totalReasoning = whole(total, "reasoning_output_tokens");
        usage.totalTokens = whole(total, "total_tokens");

        return usage;
    }

    /// @brief La ficha de acceso de Claude Code y su vencimiento; vacía si el archivo no tiene una sesión de línea de comandos.
    struct SignIn
    {
        qint64 expires = 0;
        bool found = false;
        QString plan;
        QString token;
    };

    SignIn readSignIn(const QByteArray &json)
    {
        SignIn result;
        const QJsonObject oauth = QJsonDocument::fromJson(json).object().value(QStringLiteral("claudeAiOauth")).toObject();

        if (oauth.isEmpty())
            return result;

        result.found = true;
        result.expires = static_cast<qint64>(oauth.value(QStringLiteral("expiresAt")).toDouble(0));
        result.plan = QuotaMonitor::claudePlan(oauth.value(QStringLiteral("subscriptionType")).toString(), oauth.value(QStringLiteral("rateLimitTier")).toString());
        result.token = oauth.value(QStringLiteral("accessToken")).toString();

        return result;
    }
} // namespace

QuotaMonitor::QuotaMonitor(QObject *parent)
    : QuotaMonitor(Paths{AppPaths::localDir() + QStringLiteral("/claude-quota.json"), QDir::homePath() + QStringLiteral("/.claude/.credentials.json"), QDir::homePath() + QStringLiteral("/.codex/sessions")}, parent)
{
}

QuotaMonitor::QuotaMonitor(const Paths &paths, QObject *parent)
    : QObject(parent)
    , paths_(paths)
{
    claude_ = readCache(now());

    timer_.setInterval(5000);

    connect(&timer_, &QTimer::timeout, this, [this] { tick(now()); });

    timer_.start();
}

bool QuotaMonitor::applyClaudeReply(const QString &plan, const QJsonObject &reply, qint64 at)
{
    const QList<Limit> limits = claudeLimits(reply);

    if (limits.isEmpty())
    {
        claude_ = keep(plan, QStringLiteral("Anthropic sent a quota reply this version doesn't recognize"));

        return false;
    }

    Provider provider;

    provider.extra = claudeExtra(reply);
    provider.id = QStringLiteral("claude");
    provider.limits = limits;
    provider.name = QStringLiteral("Claude");
    provider.plan = plan;
    provider.updatedAt = at;
    claude_ = provider;
    saveCache();

    return true;
}

qint64 QuotaMonitor::claudeDelayMs(bool ok, int failures, qint64 retryAfterMs)
{
    if (ok)
        return HealthyMs;

    const qint64 backoff = static_cast<qint64>(std::min(15.0, std::pow(2.0, qBound(1, failures, 10) - 1)) * 60000);

    if (retryAfterMs < 0)
        return backoff;

    // Un poco más allá de lo que dice el servidor.
    const qint64 wait = qBound<qint64>(0, retryAfterMs, 3600000LL) + 5000;

    return std::max(wait, backoff);
}

QString QuotaMonitor::claudeExtra(const QJsonObject &reply)
{
    const QJsonObject extra = reply.value(QStringLiteral("extra_usage")).toObject();

    if (extra.isEmpty())
        return {};

    const bool reached = extra.value(QStringLiteral("spend_limit_reached")).toBool();
    const bool enabled = extra.value(QStringLiteral("is_enabled")).toBool();
    const QString percent = QString::number(static_cast<int>(std::lround(numberOf(extra, "utilization").value_or(0))));

    if (reached && enabled)
        return QStringLiteral("Limit reached · Extra usage on · %1%").arg(percent);

    if (reached)
        return QStringLiteral("Limit reached");

    if (enabled)
        return QStringLiteral("Extra usage on · %1%").arg(percent);

    return {};
}

QList<QuotaMonitor::Limit> QuotaMonitor::claudeLimits(const QJsonObject &reply)
{
    QList<Limit> list;

    for (const QJsonValue &value : reply.value(QStringLiteral("limits")).toArray())
    {
        const QJsonObject object = value.toObject();
        const QString kind = object.value(QStringLiteral("kind")).toString();
        const QString model = object.value(QStringLiteral("scope")).toObject().value(QStringLiteral("model")).toObject().value(QStringLiteral("display_name")).toString();
        Limit limit;
        qint64 window = 0;

        if (kind == QLatin1String("session"))
        {
            limit.label = QStringLiteral("5-hour session");
            window = 5 * 3600;
        }
        else if (kind == QLatin1String("weekly_all"))
        {
            limit.label = QStringLiteral("Weekly");
            window = 7 * 86400;
        }
        else if (kind == QLatin1String("weekly_scoped"))
        {
            limit.label = QStringLiteral("Weekly · %1").arg(model.isEmpty() ? QStringLiteral("model") : model);
            window = 7 * 86400;
        }
        else
        {
            limit.label = kind.isEmpty() ? QStringLiteral("Limit") : kind;
        }

        limit.percent = numberOf(object, "percent").value_or(0);
        limit.resetsAt = iso(object.value(QStringLiteral("resets_at")).toString());
        limit.severity = object.value(QStringLiteral("severity")).toString(QStringLiteral("normal"));

        if (window > 0)
            limit.windowSec = window;

        list.append(limit);
    }

    if (list.isEmpty())
    {
        // El formato antiguo: five_hour y seven_day.
        const struct
        {
            const char *key;
            const char *label;
            qint64 window;
        } legacy[] = {{"five_hour", "5-hour session", 18000}, {"seven_day", "Weekly", 604800}};

        for (const auto &entry : legacy)
        {
            const QJsonObject object = reply.value(QLatin1String(entry.key)).toObject();

            if (object.isEmpty())
                continue;

            Limit limit;

            limit.label = QLatin1String(entry.label);
            limit.percent = numberOf(object, "utilization").value_or(0);
            limit.resetsAt = iso(object.value(QStringLiteral("resets_at")).toString());
            limit.windowSec = entry.window;
            list.append(limit);
        }
    }

    const QJsonObject spend = reply.value(QStringLiteral("spend")).toObject();

    if (list.isEmpty() && !spend.isEmpty() && spend.value(QStringLiteral("enabled")) != QJsonValue(false))
    {
        const auto used = moneyValue(spend, "used");
        const auto cap = moneyValue(spend, "limit");
        std::optional<double> percent = numberOf(spend, "percent");

        if (!percent && used && cap && cap->first > 0)
            percent = used->first / cap->first * 100;

        if (percent)
        {
            Limit limit;
            const double clamped = qBound(0.0, *percent, 100.0);

            limit.label = QStringLiteral("Monthly spend");
            limit.percent = clamped;
            limit.severity = spend.value(QStringLiteral("severity")).toString(clamped >= 80 ? QStringLiteral("warning") : QStringLiteral("normal"));

            if (used && cap)
                limit.resetDescription = money(used->first, used->second) + QStringLiteral(" / ") + money(cap->first, cap->second);

            list.append(limit);
        }
    }

    return list;
}

QString QuotaMonitor::claudePlan(const QString &subscription, const QString &tier)
{
    QString label;

    if (subscription == QLatin1String("team"))
        label = QStringLiteral("Team");
    else if (subscription == QLatin1String("max"))
        label = QStringLiteral("Max");
    else if (subscription == QLatin1String("pro"))
        label = QStringLiteral("Pro");
    else if (subscription == QLatin1String("enterprise"))
        label = QStringLiteral("Enterprise");
    else
        label = subscription;

    const QRegularExpressionMatch match = QRegularExpression(QStringLiteral("max_(\\d+x)")).match(tier);

    if (match.hasMatch())
    {
        QString plan = QStringLiteral("%1 · Max %2").arg(label, match.captured(1));

        while (plan.startsWith(QLatin1Char(' ')) || plan.startsWith(QChar(0x00B7)))
            plan.remove(0, 1);

        return plan.trimmed();
    }

    return label.isEmpty() ? QStringLiteral("Claude") : label;
}

std::optional<QuotaMonitor::Provider> QuotaMonitor::readCodex() const
{
    if (!QFileInfo(paths_.codexSessions).isDir())
        return std::nullopt;

    QList<QFileInfo> files;
    QDirIterator walk(paths_.codexSessions, {QStringLiteral("rollout-*.jsonl")}, QDir::Files, QDirIterator::Subdirectories);

    while (walk.hasNext())
    {
        walk.next();
        files.append(walk.fileInfo());
    }

    std::sort(files.begin(), files.end(), [](const QFileInfo &a, const QFileInfo &b) { return a.lastModified() > b.lastModified(); });

    for (int i = 0; i < qMin<qsizetype>(5, files.size()); ++i)
    {
        const QByteArray line = lastLineWith(files[i].absoluteFilePath(), "\"rate_limits\"");

        if (line.isEmpty())
            continue;

        const QJsonObject limits = QJsonDocument::fromJson(line).object().value(QStringLiteral("payload")).toObject().value(QStringLiteral("rate_limits")).toObject();

        if (limits.isEmpty())
            continue;

        Provider provider;
        const qint64 modified = files[i].lastModified().toMSecsSinceEpoch();

        for (const char *key : {"primary", "secondary"})
        {
            const QJsonObject window = limits.value(QLatin1String(key)).toObject();

            if (window.isEmpty())
                continue;

            const qint64 minutes = static_cast<qint64>(numberOf(window, "window_minutes").value_or(0));
            Limit limit;

            limit.label = minutes == 300 ? QStringLiteral("5-hour") : minutes == 10080 ? QStringLiteral("Weekly") : minutes >= 1440 ? QStringLiteral("%1-day").arg(minutes / 1440) : minutes > 0 ? QStringLiteral("%1-hour").arg(minutes / 60) : QLatin1String(key);
            limit.percent = numberOf(window, "used_percent").value_or(0);

            if (window.value(QStringLiteral("resets_at")).isDouble())
                limit.resetsAt = static_cast<qint64>(window.value(QStringLiteral("resets_at")).toDouble()) * 1000;
            else if (const std::optional<double> seconds = numberOf(window, "resets_in_seconds"))
                limit.resetsAt = modified + static_cast<qint64>(*seconds * 1000);

            limit.severity = limit.percent >= 95 ? QStringLiteral("critical") : limit.percent >= 80 ? QStringLiteral("warning") : QStringLiteral("normal");

            if (minutes > 0)
                limit.windowSec = minutes * 60;

            provider.limits.append(limit);
        }

        const QJsonObject credits = limits.value(QStringLiteral("credits")).toObject();

        if (!credits.isEmpty())
        {
            if (credits.value(QStringLiteral("unlimited")).toBool())
                provider.extra = QStringLiteral("Credits: unlimited");
            else if (credits.value(QStringLiteral("has_credits")).toBool() && !credits.value(QStringLiteral("balance")).toString().isEmpty())
                provider.extra = QStringLiteral("Credits: ") + QLocale::c().toString(static_cast<qint64>(std::lround(credits.value(QStringLiteral("balance")).toString().toDouble())));
            else if (credits.value(QStringLiteral("has_credits")) == QJsonValue(false))
                provider.extra = QStringLiteral("Credits not enabled");
        }

        const bool reached = std::any_of(provider.limits.begin(), provider.limits.end(), [](const Limit &l) { return l.percent >= 100; }) || limits.value(QStringLiteral("rate_limit_reached_type")).isString() || limits.value(QStringLiteral("spend_control_reached")).toBool();

        if (reached)
            provider.extra = provider.extra.isEmpty() ? QStringLiteral("Limit reached") : QStringLiteral("Limit reached · ") + provider.extra;

        QString plan = limits.value(QStringLiteral("plan_type")).toString();

        provider.codex = codexUsage(files[i].absoluteFilePath());
        provider.id = QStringLiteral("codex");
        provider.name = QStringLiteral("Codex");
        provider.plan = plan.isEmpty() ? QStringLiteral("Codex") : plan.left(1).toUpper() + plan.mid(1);
        provider.updatedAt = modified;

        return provider;
    }

    Provider provider;

    provider.error = QStringLiteral("No quota data in recent sessions");
    provider.id = QStringLiteral("codex");
    provider.name = QStringLiteral("Codex");
    provider.plan = QStringLiteral("Codex");

    return provider;
}

QuotaMonitor::Provider QuotaMonitor::rolled(const Provider &provider, qint64 at)
{
    const bool any = std::any_of(provider.limits.begin(), provider.limits.end(), [at](const Limit &l) { return l.resetsAt && *l.resetsAt <= at; });

    if (!any)
        return provider;

    Provider result = provider;

    for (Limit &limit : result.limits)
    {
        if (limit.resetsAt && *limit.resetsAt <= at)
        {
            limit.deltaPercent.reset();
            limit.expectedPercent.reset();
            limit.paceOnTrack.reset();
            limit.percent = 0;
            limit.resetDescription.clear();
            limit.resetsAt.reset();
            limit.severity = QStringLiteral("normal");
        }
    }

    const QString reached = QStringLiteral("Limit reached");

    if (result.extra.startsWith(reached) && !std::any_of(result.limits.begin(), result.limits.end(), [](const Limit &l) { return l.percent >= 100; }))
        result.extra = result.extra.size() > reached.size() + 3 ? result.extra.mid(reached.size() + 3) : QString();

    return result;
}

QJsonArray QuotaMonitor::snapshot(qint64 at) const
{
    QJsonArray array;
    std::optional<Provider> claude = claude_;
    std::optional<Provider> codex = readCodex();

    if (!claude)
    {
        // Claude Code no está instalado aquí: no hay tarjeta de Claude.
    }

    if (claude)
        array.append(toJson(rolled(*claude, at)));

    if (codex)
        array.append(toJson(rolled(*codex, at)));

    return array;
}

void QuotaMonitor::tick(qint64 at)
{
    tickClaude(at);
}

QJsonObject QuotaMonitor::toJson(const Provider &provider)
{
    QJsonArray limits;

    for (const Limit &limit : provider.limits)
    {
        limits.append(QJsonObject{
            {"label", limit.label},
            {"percent", limit.percent},
            {"resetsAt", limit.resetsAt ? QJsonValue(static_cast<double>(*limit.resetsAt)) : QJsonValue(QJsonValue::Null)},
            {"windowSec", limit.windowSec ? QJsonValue(static_cast<double>(*limit.windowSec)) : QJsonValue(QJsonValue::Null)},
            {"severity", limit.severity},
            {"resetDescription", limit.resetDescription.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(limit.resetDescription)},
            {"deltaPercent", limit.deltaPercent ? QJsonValue(*limit.deltaPercent) : QJsonValue(QJsonValue::Null)},
            {"expectedPercent", limit.expectedPercent ? QJsonValue(*limit.expectedPercent) : QJsonValue(QJsonValue::Null)},
            {"paceOnTrack", limit.paceOnTrack ? QJsonValue(*limit.paceOnTrack) : QJsonValue(QJsonValue::Null)},
        });
    }

    const auto optional = [](const std::optional<qint64> &value) { return value ? QJsonValue(static_cast<double>(*value)) : QJsonValue(QJsonValue::Null); };
    QJsonValue codex = QJsonValue(QJsonValue::Null);

    if (provider.codex)
    {
        const CodexUsage &u = *provider.codex;

        codex = QJsonObject{{"model", u.model.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(u.model)},
                            {"effort", u.effort.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(u.effort)},
                            {"totalInput", optional(u.totalInput)},
                            {"totalCached", optional(u.totalCached)},
                            {"totalOutput", optional(u.totalOutput)},
                            {"totalReasoning", optional(u.totalReasoning)},
                            {"totalTokens", optional(u.totalTokens)},
                            {"lastInput", optional(u.lastInput)},
                            {"lastOutput", optional(u.lastOutput)},
                            {"contextWindow", optional(u.contextWindow)},
                            {"updatedAt", static_cast<double>(u.updatedAt)}};
    }

    return QJsonObject{
        {"id", provider.id},
        {"name", provider.name},
        {"plan", provider.plan},
        {"limits", limits},
        {"extra", provider.extra.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(provider.extra)},
        {"updatedAt", optional(provider.updatedAt)},
        {"error", provider.error.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(provider.error)},
        {"codex", codex},
        {"source", provider.source},
    };
}

void QuotaMonitor::fetchClaude(const QString &plan, const QString &token, const QString &print, qint64 at)
{
    QNetworkRequest request(QUrl(QStringLiteral("https://api.anthropic.com/api/oauth/usage")));

    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PhoneBox/") + QStringLiteral(PHONEBOX_VERSION));
    request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    request.setRawHeader("anthropic-beta", "oauth-2025-04-20");
    request.setTransferTimeout(15000);

    fetching_ = true;

    QNetworkReply *reply = network_.get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply, plan, print, at] {
        reply->deleteLater();
        fetching_ = false;

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        qint64 retryAfter = -1;

        if (reply->hasRawHeader("Retry-After"))
        {
            bool ok = false;
            const qint64 seconds = reply->rawHeader("Retry-After").toLongLong(&ok);

            retryAfter = ok ? seconds * 1000 : 5 * 60000;
        }

        if (status == 0)
        {
            // La petición no llegó al servidor: se muestra solo cuando se agotan los reintentos rápidos, o si no hay otra lectura.
            PHONEBOX_DEBUG() << "cuota de Claude:" << reply->errorString();

            if (++offline_ > OfflineRetries || !claude_ || claude_->limits.isEmpty())
                claude_ = keep(plan, QStringLiteral("Could not reach Anthropic: ") + reply->errorString());

            finishClaude(Result::Offline, plan, print, at, -1);

            return;
        }

        offline_ = 0;

        if (status == 429 || status == 503)
        {
            // Preguntar antes de Retry-After solo mantiene el límite: se espera al menos eso.
            finishClaude(Result::Limited, plan, print, at, retryAfter < 0 ? 5 * 60000 : retryAfter);

            return;
        }

        if (status == 401)
        {
            claude_ = keep(plan, RefusedMessage);
            finishClaude(Result::Refused, plan, print, at, -1);

            return;
        }

        if (status < 200 || status >= 300)
        {
            claude_ = keep(plan, QStringLiteral("Could not fetch quota (HTTP %1)").arg(status));
            finishClaude(Result::Failed, plan, print, at, -1);

            return;
        }

        const QByteArray body = reply->readAll();

        // Un portal cautivo o un formato que esta versión no conoce: se conserva la última lectura.
        finishClaude(applyClaudeReply(plan, QJsonDocument::fromJson(body).object(), at) ? Result::Ok : Result::Unrecognized, plan, print, at, -1);
    });
}

void QuotaMonitor::finishClaude(Result result, const QString &plan, const QString &print, qint64 at, qint64 retryAfterMs)
{
    Q_UNUSED(plan)

    switch (result)
    {
    case Result::Ok:
        failures_ = offline_ = 0;
        nextAt_ = at + HealthyMs;

        break;
    case Result::Refused:
        claudeRefused_ = print;
        claudeRefusedAt_ = at;
        awaitingToken_ = true;
        nextAt_ = at + TokenRecheckMs;

        break;
    case Result::Offline:
        // Normalmente un equipo que acaba de despertar: se conserva la lectura (se muestra su edad) y se mira pronto otra vez.
        nextAt_ = offline_ <= OfflineRetries ? at + OfflineRetryMs : at + claudeDelayMs(false, ++failures_, -1);

        break;
    case Result::Unrecognized:
        nextAt_ = at + std::max(UnrecognizedMs, claudeDelayMs(false, ++failures_, -1));

        break;
    case Result::Limited:
    case Result::Failed:
        nextAt_ = at + claudeDelayMs(false, ++failures_, retryAfterMs);

        if (result == Result::Limited)
            claude_ = keep(plan, QStringLiteral("Anthropic is limiting quota checks; trying again at %1").arg(QDateTime::fromMSecsSinceEpoch(nextAt_).toString(QStringLiteral("HH:mm"))));

        break;
    }
}

QuotaMonitor::Provider QuotaMonitor::keep(const QString &plan, const QString &error) const
{
    if (claude_ && !claude_->limits.isEmpty())
    {
        Provider provider = *claude_;

        provider.error = error;
        provider.plan = plan;

        return provider;
    }

    Provider provider;

    provider.error = error;
    provider.id = QStringLiteral("claude");
    provider.name = QStringLiteral("Claude");
    provider.plan = plan;

    return provider;
}

std::optional<QuotaMonitor::Provider> QuotaMonitor::readCache(qint64 at) const
{
    QFile file(paths_.cache);

    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;

    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();

    if (object.value(QStringLiteral("id")).toString() != QLatin1String("claude") || !object.value(QStringLiteral("updatedAt")).isDouble() || at - static_cast<qint64>(object.value(QStringLiteral("updatedAt")).toDouble()) > CacheMaxAgeMs)
        return std::nullopt;

    Provider provider;

    provider.extra = object.value(QStringLiteral("extra")).toString();
    provider.id = QStringLiteral("claude");
    provider.name = QStringLiteral("Claude");
    provider.plan = object.value(QStringLiteral("plan")).toString();
    provider.updatedAt = static_cast<qint64>(object.value(QStringLiteral("updatedAt")).toDouble());

    for (const QJsonValue &value : object.value(QStringLiteral("limits")).toArray())
    {
        const QJsonObject o = value.toObject();
        Limit limit;

        limit.label = o.value(QStringLiteral("label")).toString();
        limit.percent = o.value(QStringLiteral("percent")).toDouble();
        limit.resetDescription = o.value(QStringLiteral("resetDescription")).toString();
        limit.severity = o.value(QStringLiteral("severity")).toString(QStringLiteral("normal"));

        if (o.value(QStringLiteral("resetsAt")).isDouble())
            limit.resetsAt = static_cast<qint64>(o.value(QStringLiteral("resetsAt")).toDouble());

        if (o.value(QStringLiteral("windowSec")).isDouble())
            limit.windowSec = static_cast<qint64>(o.value(QStringLiteral("windowSec")).toDouble());

        provider.limits.append(limit);
    }

    return provider.limits.isEmpty() ? std::nullopt : std::optional<Provider>(provider);
}

void QuotaMonitor::saveCache() const
{
    if (!claude_ || paths_.cache.isEmpty())
        return;

    QDir().mkpath(QFileInfo(paths_.cache).absolutePath());
    AppPaths::writePrivate(paths_.cache, QJsonDocument(toJson(*claude_)).toJson(QJsonDocument::Compact));
}

void QuotaMonitor::tickClaude(qint64 at)
{
    if (fetching_)
        return;

    // Un reloj atrasado (una corrección de NTP, una máquina reanudada) no debe dejar la consulta esperando más de lo que puede pedir el retardo.
    if (nextAt_ - at > 3605000)
        nextAt_ = at + 3605000;

    if (credsReadAt_ > at)
        credsReadAt_ = 0;

    if (awaitingToken_ ? at - credsReadAt_ < TokenRecheckMs : at < nextAt_)
        return;

    credsReadAt_ = at;

    // Claude Code puede estar reescribiendo el archivo en este momento: se reintenta en la siguiente pasada.
    QFile file(paths_.claudeCredentials);

    if (!file.open(QIODevice::ReadOnly))
    {
        // Claude Code no está configurado aquí.
        awaitingToken_ = false;
        nextAt_ = at + HealthyMs;

        return;
    }

    const SignIn signIn = readSignIn(file.readAll());

    if (!signIn.found)
    {
        claude_ = keep(QStringLiteral("Claude"), QStringLiteral("Not signed in to Claude Code"));
        awaitingToken_ = true;

        return;
    }

    const QString print = signIn.token.isEmpty() ? QString() : fingerprint(signIn.token);
    QString wait;

    // Un plan sin ficha es lo que deja la aplicación de escritorio de Claude: guarda su sesión para sí, así que solo sirve una de la línea de comandos.
    if (signIn.token.isEmpty())
        wait = QStringLiteral("No Claude Code sign-in here; Claude Desktop doesn't share its own. Run claude to sign in");
    else if (signIn.expires > 0 && signIn.expires - at < TokenMarginMs)
        wait = QStringLiteral("Token expired; it will refresh when Claude Code runs");
    else if (print == claudeRefused_ && at - claudeRefusedAt_ >= 0 && at - claudeRefusedAt_ < RefusedRetryMs)
        wait = RefusedMessage;

    awaitingToken_ = !wait.isEmpty();

    if (awaitingToken_)
    {
        claude_ = keep(signIn.plan, wait);

        return;
    }

    if (at < nextAt_)
        return;

    fetchClaude(signIn.plan, signIn.token, print, at);
}
