

// own
#include <ApprovalStore.hpp>
#include <PushStore.hpp>

// qt
#include <algorithm>
#include <QDateTime>
#include <QJsonArray>
#include <QRandomGenerator>
#include <QTimer>

#define CLASS_NAME "ApprovalStore"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"
#define PHONEBOX_DEBUG() qDebug().noquote() << "[" CLASS_NAME "]"

namespace
{
    qint64 now() { return QDateTime::currentMSecsSinceEpoch(); }
} // namespace

ApprovalStore::ApprovalStore(PushStore &push, QObject *parent)
    : QObject(parent)
    , push_(push)
{
}

qint64 ApprovalStore::agentNow() const { return now(); }

QString ApprovalStore::ask(const Approval &approval, Answer answer)
{
    const qint64 left = approval.expiresAt - now();

    if (left <= 0)
    {
        answer({});

        return {};
    }

    entries_.insert(approval.id, Entry{approval, std::move(answer)});
    push_.publish(QStringLiteral("approval"), QJsonObject{{"id", approval.id}});
    PHONEBOX_INFO() << QStringLiteral("solicitud %1: %2 en %3 enviada al teléfono").arg(approval.id, approval.tool, approval.project);

    // Exactamente el tiempo que queda: pasado el vencimiento `decide` ya no acepta nada.
    QTimer::singleShot(left, this, [this, id = approval.id] { finish(id, {}); });

    return approval.id;
}

void ApprovalStore::cancel(const QString &id) { finish(id, {}); }

bool ApprovalStore::decide(const QString &id, const QString &decision, const QString &value, qint64 nowMs)
{
    const auto found = entries_.constFind(id);

    if (found == entries_.constEnd())
        return false;

    const Approval &approval = found->approval;

    if (approval.expiresAt <= nowMs)
        return false;

    QString result;

    if (approval.kind == QLatin1String("question") && approval.reply && decision == QLatin1String("skip"))
    {
        // «Hecho» en una tarjeta de respuesta termina la espera sin respuesta alguna, para que nunca se confunda con una respuesta que diga «skip».
        PHONEBOX_INFO() << QStringLiteral("solicitud %1: %2 desde el teléfono").arg(id, decision);
        finish(id, {});

        return true;
    }

    if (approval.kind == QLatin1String("question"))
    {
        QString typed = value.trimmed();

        if (typed.size() > 500)
            typed.truncate(500);

        if (decision == QLatin1String("skip") && approval.options.isEmpty() && !approval.custom)
        {
            result = QStringLiteral("skip");
        }
        else if (decision == QLatin1String("answer") && !value.isEmpty() && std::any_of(approval.options.begin(), approval.options.end(), [&value](const Option &option) { return option.value == value; }))
        {
            result = value;
        }
        else if (decision == QLatin1String("answer") && approval.custom && !typed.isEmpty())
        {
            result = typed;
        }
    }
    else if (decision == QLatin1String("allow") || decision == QLatin1String("deny"))
    {
        result = decision;
    }
    else if (decision == QLatin1String("always") && approval.always && nowMs >= approval.alwaysNotBefore)
    {
        result = decision;
    }

    if (result.isEmpty())
    {
        PHONEBOX_DEBUG() << QStringLiteral("solicitud %1: rechazada %2 (no es una respuesta de esta tarjeta)").arg(id, decision);

        return false;
    }

    PHONEBOX_INFO() << QStringLiteral("solicitud %1: %2 desde el teléfono").arg(id, decision);
    finish(id, result);

    return true;
}

QJsonObject ApprovalStore::json() const
{
    QList<Approval> items;
    const qint64 nowMs = now();

    for (const Entry &entry : entries_)
        if (entry.approval.expiresAt > nowMs)
            items.append(entry.approval);

    std::sort(items.begin(), items.end(), [](const Approval &a, const Approval &b) { return a.createdAt < b.createdAt; });

    QJsonArray array;

    for (const Approval &approval : items)
        array.append(toJson(approval));

    return QJsonObject{{"items", array}, {"now", static_cast<double>(nowMs)}};
}

QString ApprovalStore::newId()
{
    QByteArray bytes(6, 0);

    for (int i = 0; i < 6; ++i)
        bytes[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));

    return QString::fromLatin1(bytes.toHex());
}

int ApprovalStore::pending() const { return static_cast<int>(entries_.size()); }

QJsonObject ApprovalStore::toJson(const Approval &approval)
{
    QJsonArray options;

    for (const Option &option : approval.options)
        options.append(QJsonObject{{"value", option.value}, {"label", option.label}, {"description", option.description.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(option.description)}});

    return QJsonObject{
        {"id", approval.id},
        {"source", approval.source},
        {"session", approval.session},
        {"project", approval.project},
        {"cwd", approval.cwd},
        {"tool", approval.tool},
        {"detail", approval.detail},
        {"description", approval.description.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(approval.description)},
        {"createdAt", static_cast<double>(approval.createdAt)},
        {"expiresAt", static_cast<double>(approval.expiresAt)},
        {"kind", approval.kind},
        {"options", approval.options.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(options)},
        {"custom", approval.custom},
        {"always", approval.always},
        {"alwaysNotBefore", static_cast<double>(approval.alwaysNotBefore)},
        {"alwaysPattern", approval.alwaysPattern.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(approval.alwaysPattern)},
        {"highRisk", approval.highRisk},
        {"reply", approval.reply},
        {"untitledProject", QJsonValue(QJsonValue::Null)},
    };
}

int ApprovalStore::withdraw(const QString &source, const QString &session, const QString &tool, const QString &detail, const QString &exceptTool)
{
    QStringList ids;

    for (const Entry &entry : entries_)
    {
        const Approval &a = entry.approval;

        if (a.source != source || a.session != session)
            continue;

        if (!tool.isEmpty() && (a.tool != tool || a.detail != detail))
            continue;

        if (!exceptTool.isEmpty() && a.tool == exceptTool)
            continue;

        ids.append(a.id);
    }

    for (const QString &id : ids)
    {
        PHONEBOX_INFO() << QStringLiteral("solicitud %1: contestada en el equipo, retirada del teléfono").arg(id);
        finish(id, {});
    }

    return static_cast<int>(ids.size());
}

void ApprovalStore::finish(const QString &id, const QString &result)
{
    const auto found = entries_.find(id);

    if (found == entries_.end())
        return;

    const Answer answer = found->answer;

    entries_.erase(found);
    push_.publish(QStringLiteral("approval-done"), QJsonObject{{"id", id}});

    if (answer)
        answer(result);
}
