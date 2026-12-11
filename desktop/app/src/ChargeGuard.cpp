

// own
#include <ChargeGuard.hpp>
#include <HomeAssistantSwitch.hpp>

// qt
#include <QDateTime>

#define CLASS_NAME "ChargeGuard"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"
#define PHONEBOX_WARNING() qWarning().noquote() << "[" CLASS_NAME "]"

ChargeGuard::ChargeGuard(Hooks hooks, QObject *parent)
    : QObject(parent)
    , hooks_(std::move(hooks))
{
    if (!hooks_.homeAssistant)
        hooks_.homeAssistant = [](const QString &, bool) { return QStringLiteral("Home Assistant is not set up"); };

    if (!hooks_.clock)
        hooks_.clock = [] { return QDateTime::currentMSecsSinceEpoch(); };

    timer_.setInterval(30000);
    connect(&timer_, &QTimer::timeout, this, &ChargeGuard::check);
    timer_.start();
}

void ChargeGuard::check()
{
    const QJsonObject charge = hooks_.config();

    if (!charge.value(QStringLiteral("enabled")).toBool())
    {
        // Apagada la protección con la corriente cortada: se devuelve la corriente.
        if (last_ == QLatin1String("off"))
            switchCore(charge, QStringLiteral("on"));

        return;
    }

    const QString action = decide(charge.value(QStringLiteral("min")).toInt(50), charge.value(QStringLiteral("max")).toInt(80), hooks_.report(), hooks_.clock(), last_, lastAt_);

    if (!action.isEmpty())
        switchCore(charge, action);
}

QString ChargeGuard::decide(int min, int max, const std::optional<PhoneBattery::Report> &report, qint64 now, const QString &last, qint64 lastAt)
{
    // Se perdió al teléfono: nunca se le deja sin corriente.
    if (!report || now - report->at < 0 || now - report->at > SilentMs)
        return last == QLatin1String("off") ? QStringLiteral("on") : QString();

    const bool retry = now - lastAt > RetryMs;

    if (report->level >= max && report->plugged && (last != QLatin1String("off") || retry))
        return QStringLiteral("off");

    if (report->level <= min && !report->plugged && (last != QLatin1String("on") || retry))
        return QStringLiteral("on");

    return {};
}

QJsonObject ChargeGuard::status() const
{
    return QJsonObject{{"phone", PhoneBattery::json()}, {"power", last_.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(last_)}, {"switchedAt", lastAt_ == 0 ? QJsonValue(QJsonValue::Null) : QJsonValue(static_cast<double>(lastAt_))}, {"error", error_.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(error_)}};
}

QString ChargeGuard::switchPower(const QString &action)
{
    if (action != QLatin1String("on") && action != QLatin1String("off"))
        return QStringLiteral("unknown action");

    return switchCore(hooks_.config(), action);
}

QString ChargeGuard::switchCore(const QJsonObject &charge, const QString &action)
{
    QString error;

    if (charge.value(QStringLiteral("method")).toString(QStringLiteral("ha")) == QLatin1String("shortcuts"))
    {
        const QString id = charge.value(action == QLatin1String("on") ? QStringLiteral("onShortcut") : QStringLiteral("offShortcut")).toString();

        error = id.trimmed().isEmpty() ? QStringLiteral("no shortcut set for power %1").arg(action) : hooks_.runShortcut(id);
    }
    else
    {
        const QString entity = charge.value(QStringLiteral("entity")).toString().trimmed();

        error = entity.isEmpty() ? QStringLiteral("no Home Assistant entity set") : hooks_.homeAssistant(entity, action == QLatin1String("on"));
    }

    // Un «encender» que falla deja el enchufe apagado: se conserva el estado viejo para volver a pedirlo en la siguiente vuelta.
    if (error.isEmpty())
        last_ = action;

    lastAt_ = hooks_.clock();
    error_ = error;

    if (error.isEmpty())
        PHONEBOX_INFO() << QStringLiteral("corriente %1 (teléfono al %2 %)").arg(action).arg(PhoneBattery::last() ? PhoneBattery::last()->level : -1);
    else
        PHONEBOX_WARNING() << QStringLiteral("no se pudo poner la corriente en %1: %2").arg(action, error);

    return error;
}
