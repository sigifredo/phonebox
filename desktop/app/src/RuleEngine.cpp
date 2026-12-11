

// own
#include <PushStore.hpp>
#include <RuleEngine.hpp>

// qt
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonValue>
#include <QRegularExpression>

#define CLASS_NAME "RuleEngine"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"

namespace
{
    /// @brief Los picos de CPU son normales: la regla de CPU espera tanto salvo que traiga su propio «durante».
    constexpr int CpuSustainSec = 15;

    QStringList names(const QString &match)
    {
        QStringList out;

        for (const QString &name : match.split(QLatin1Char('|'), Qt::SkipEmptyParts))
            if (!name.trimmed().isEmpty())
                out.append(name.trimmed());

        return out;
    }

    bool containsAny(const QString &text, const QStringList &list)
    {
        for (const QString &name : list)
            if (text.contains(name, Qt::CaseInsensitive))
                return true;

        return false;
    }

    /// @brief Un valor de la regla escrito como texto: JSON si lo es (`true`, `5`, `{"a":1}`), y si no el texto mismo.
    QJsonValue parseValue(const QString &text)
    {
        const QJsonDocument document = QJsonDocument::fromJson(QByteArrayLiteral("[") + text.toUtf8() + QByteArrayLiteral("]"));

        return document.isArray() && document.array().size() == 1 ? document.array().first() : QJsonValue(text);
    }

    QString textOf(const QJsonValue &value)
    {
        if (value.isString())
            return value.toString();

        if (value.isBool())
            return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");

        if (value.isDouble())
            return QString::number(value.toDouble(), 'g', 15);

        if (value.isArray())
            return QString::fromUtf8(QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact));

        if (value.isObject())
            return QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));

        return {};
    }

    QString age(qint64 ms)
    {
        if (ms < 120000)
            return QStringLiteral("%1 s").arg(qMax<qint64>(0, ms / 1000));

        if (ms < 2 * 3600000)
            return QStringLiteral("%1 min").arg(ms / 60000);

        if (ms < 2 * 86400000LL)
            return QStringLiteral("%1 h").arg(ms / 3600000);

        return QStringLiteral("%1 days").arg(ms / 86400000LL);
    }

    bool clockTime(const QString &text, QTime &time, bool &endOfDay)
    {
        endOfDay = text == QLatin1String("24:00") || text == QLatin1String("24:00:00");

        if (endOfDay)
            return true;

        static const QRegularExpression pattern(QStringLiteral("^([01]?\\d|2[0-3]):([0-5]\\d)(?::([0-5]\\d))?$"));
        const QRegularExpressionMatch match = pattern.match(text);

        if (!match.hasMatch())
            return false;

        time = QTime(match.captured(1).toInt(), match.captured(2).toInt(), match.captured(3).toInt());

        return true;
    }

    int minutesOf(const QTime &time) { return time.hour() * 60 + time.minute(); }
} // namespace

RuleEngine::RuleEngine(PushStore &push, Probes probes, Actions actions, QObject *parent)
    : QObject(parent)
    , actions_(std::move(actions))
    , probes_(std::move(probes))
    , push_(push)
{
    if (!probes_.clock)
        probes_.clock = [] { return QDateTime::currentDateTime(); };

    startedAt_ = probes_.clock().toMSecsSinceEpoch();

    timer_.setInterval(1000);
    connect(&timer_, &QTimer::timeout, this, &RuleEngine::evaluate);

    // Que los monitores den su primera lectura antes de la primera vuelta.
    QTimer::singleShot(3000, this, [this] { timer_.start(); });
}

const QStringList &RuleEngine::actions()
{
    static const QStringList list = {QStringLiteral("goto"), QStringLiteral("notify"), QStringLiteral("push"), QStringLiteral("shortcut"), QStringLiteral("night")};

    return list;
}

QStringList RuleEngine::active() const { return active_; }

bool RuleEngine::allowed(const QJsonObject &rule, const QDateTime &now)
{
    const QString during = rule.value(QStringLiteral("during")).toString();

    return onDay(rule.value(QStringLiteral("days")).toString(), now.date().dayOfWeek()) && (during.trimmed().isEmpty() || inWindow(during, now.time()));
}

bool RuleEngine::compare(const QJsonValue &data, const QString &op, const QString &arg)
{
    const QJsonValue value = data.isObject() && data.toObject().contains(QStringLiteral("value")) ? data.toObject().value(QStringLiteral("value")) : data;
    bool hasNum = false;
    double num = 0;

    if (value.isDouble())
    {
        num = value.toDouble();
        hasNum = true;
    }
    else if (value.isString())
    {
        num = value.toString().toDouble(&hasNum);
    }

    bool hasArg = false;
    const double argNum = arg.toDouble(&hasArg);
    const QString text = textOf(value);

    if (op == QLatin1String(">"))
        return hasNum && hasArg && num > argNum;

    if (op == QLatin1String(">="))
        return hasNum && hasArg && num >= argNum;

    if (op == QLatin1String("<"))
        return hasNum && hasArg && num < argNum;

    if (op == QLatin1String("<="))
        return hasNum && hasArg && num <= argNum;

    if (op == QLatin1String("="))
        return hasNum && hasArg ? num == argNum : text.compare(arg, Qt::CaseInsensitive) == 0;

    if (op == QLatin1String("!="))
        return hasNum && hasArg ? num != argNum : text.compare(arg, Qt::CaseInsensitive) != 0;

    return false;
}

void RuleEngine::evaluate()
{
    QList<QJsonObject> rules;

    for (const QJsonValue &value : actions_.rules ? actions_.rules() : QJsonArray())
    {
        const QJsonObject rule = value.toObject();

        if (rule.value(QStringLiteral("enabled")).toBool(true) && triggers().contains(rule.value(QStringLiteral("when")).toString()) && actions().contains(rule.value(QStringLiteral("then")).toString()))
            rules.append(rule);
    }

    QHash<QString, QJsonObject> keys;

    // La clave es la regla entera: editarla termina la versión vieja y empieza la nueva.
    for (const QJsonObject &rule : rules)
        keys.insert(QString::fromUtf8(QJsonDocument(rule).toJson(QJsonDocument::Compact)), rule);

    const bool paused = pausedUntil() != 0;

    for (auto it = states_.begin(); it != states_.end();)
    {
        if (paused || !keys.contains(it.key()))
        {
            if (it->active && it->rule.value(QStringLiteral("whileActive")).toBool(true))
            {
                undo(it->rule);
                // Se llevó el efecto la edición o la pausa, no la condición: la versión nueva (o la regla tras la pausa) puede volver al instante.
                fired_.remove(it->rule.value(QStringLiteral("id")).toString());
            }

            it = states_.erase(it);
        }
        else
        {
            ++it;
        }
    }

    if (paused)
    {
        active_.clear();

        return;
    }

    const QDateTime clock = probes_.clock();
    const qint64 now = clock.toMSecsSinceEpoch();
    QStringList active;

    for (auto key = keys.begin(); key != keys.end(); ++key)
    {
        const QJsonObject &rule = key.value();
        State &state = states_[key.key()];

        state.rule = rule;

        QString detail;
        const bool holds = allowed(rule, clock) && check(rule, detail);

        if (holds)
        {
            state.falseSince = 0;

            if (state.trueSince == 0)
                state.trueSince = now;
        }
        else
        {
            state.trueSince = 0;

            if (state.falseSince == 0)
                state.falseSince = now;
        }

        const QString id = rule.value(QStringLiteral("id")).toString();
        const bool sustained = holds && now - state.trueSince >= sustainSec(rule) * 1000LL;
        const bool cooled = !fired_.contains(id) || now - fired_.value(id) >= rule.value(QStringLiteral("cooldownMin")).toInt() * 60000LL;

        if (sustained && !state.active && cooled)
        {
            state.active = true;
            fired_[id] = now;
            PHONEBOX_INFO() << QStringLiteral("regla %1 se cumplió (%2)").arg(id, detail);
            doAction(rule, detail);
        }
        else if (!holds && state.active && (now - state.falseSince >= ReleaseSec * 1000LL || rule.value(QStringLiteral("when")).toString() == QLatin1String("time")))
        {
            state.active = false;
            state.subjects.clear();
            PHONEBOX_INFO() << QStringLiteral("regla %1 terminó").arg(id);

            if (rule.value(QStringLiteral("whileActive")).toBool(true))
                undo(rule);
        }

        if (state.active)
            active.append(id);
    }

    active_ = active;
}

bool RuleEngine::inWindow(const QString &window, const QTime &now)
{
    const QStringList parts = window.split(QLatin1Char('-'));

    if (parts.size() > 2)
        return false;

    QTime from;
    QTime to;
    bool fromEnd = false;
    bool toEnd = false;

    if (!clockTime(parts[0].trimmed(), from, fromEnd) || fromEnd)
        return false;

    int start = minutesOf(from);
    int end = start + 1;

    if (parts.size() == 2)
    {
        if (!clockTime(parts[1].trimmed(), to, toEnd))
            return false;

        end = toEnd ? 24 * 60 : minutesOf(to);
    }

    const int current = minutesOf(now);

    return start <= end ? current >= start && current < end : current >= start || current < end;
}

QString RuleEngine::normalizeDays(const QString &days)
{
    static const QStringList week = {"mon", "tue", "wed", "thu", "fri", "sat", "sun"};

    if (days.trimmed().isEmpty())
        return {};

    QSet<QString> set;

    for (const QString &part : days.toLower().split(QRegularExpression(QStringLiteral("[,; ]+")), Qt::SkipEmptyParts))
    {
        if (part == QLatin1String("weekdays"))
            set.unite({"mon", "tue", "wed", "thu", "fri"});
        else if (part == QLatin1String("weekends"))
            set.unite({"sat", "sun"});
        else
            set.insert(part);
    }

    QStringList list;

    for (const QString &day : week)
        if (set.contains(day))
            list.append(day);

    return list.isEmpty() || list.size() == 7 ? QString() : list.join(QLatin1Char(','));
}

bool RuleEngine::onDay(const QString &days, int day)
{
    static const QStringList names = {"mon", "tue", "wed", "thu", "fri", "sat", "sun"};

    if (days.trimmed().isEmpty())
        return true;

    for (const QString &item : days.split(QLatin1Char(',')))
        if (item.trimmed().compare(names.value(day - 1), Qt::CaseInsensitive) == 0)
            return true;

    return false;
}

void RuleEngine::pause(int minutes)
{
    pausedUntil_ = minutes <= 0 ? 0 : QDateTime::currentMSecsSinceEpoch() + qMin(minutes, 24 * 60) * 60000LL;

    if (minutes <= 0)
        PHONEBOX_INFO() << "reglas reanudadas";
    else
        PHONEBOX_INFO() << QStringLiteral("reglas en pausa %1 min").arg(minutes);
}

qint64 RuleEngine::pausedUntil() const { return pausedUntil_ > QDateTime::currentMSecsSinceEpoch() ? pausedUntil_ : 0; }

bool RuleEngine::stale(const QString &key, qint64 valueAt, const QString &arg, qint64 nowMs, qint64 startedAtMs, QString &detail)
{
    // Una clave que no puede serlo (un error, una dirección pegada con su clave) nunca se cumple: así no llega al registro ni al aviso por {detail}.
    if (!PushStore::validKey(key))
        return false;

    bool ok = false;
    const double sec = arg.toDouble(&ok);

    if (!ok || !std::isfinite(sec) || sec <= 0)
        return false;

    // La cuenta empieza en el arranque como pronto: un valor de antes de reiniciar no está viejo de golpe.
    const qint64 since = qMax(valueAt, startedAtMs);

    if (nowMs - since < sec * 1000)
        return false;

    detail = valueAt == 0 ? QStringLiteral("%1: no value").arg(key) : QStringLiteral("%1: no update for %2").arg(key, age(nowMs - valueAt));

    return true;
}

void RuleEngine::test(const QJsonObject &rule) { doAction(rule, QStringLiteral("test")); }

const QStringList &RuleEngine::triggers()
{
    static const QStringList list = {"media-playing", "process-running", "app-in-front", "mic-in-use", "camera-in-use", "cpu-above", "cpu-temp-above", "phone-battery-temp-above", "idle", "time", "push", "battery-low", "always"};

    return list;
}

bool RuleEngine::check(const QJsonObject &rule, QString &detail) const
{
    detail.clear();

    const QString when = rule.value(QStringLiteral("when")).toString();
    const QString match = rule.value(QStringLiteral("match")).toString().trimmed();
    const QStringList list = names(match);
    const double value = rule.value(QStringLiteral("value")).toDouble(qQNaN());

    if (when == QLatin1String("always"))
        return true;

    if (when == QLatin1String("media-playing"))
    {
        const std::optional<MediaControl::Snapshot> media = probes_.media ? probes_.media() : std::nullopt;

        if (!media || !media->playing || (!list.isEmpty() && !containsAny(media->app, list)))
            return false;

        detail = media->artist.isEmpty() ? media->title : QStringLiteral("%1 · %2").arg(media->title, media->artist);

        return true;
    }

    if (when == QLatin1String("process-running"))
    {
        const QStringList running = probes_.processes ? probes_.processes() : QStringList();

        for (QString name : list)
        {
            if (name.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive))
                name.chop(4);

            for (const QString &process : running)
                // El nombre de un proceso de Linux se corta a 15 caracteres: un nombre más largo que empieza igual cuenta.
                if (process.compare(name, Qt::CaseInsensitive) == 0 || (process.size() >= 15 && name.startsWith(process, Qt::CaseInsensitive)))
                {
                    detail = name;

                    return true;
                }
        }

        return false;
    }

    if (when == QLatin1String("app-in-front"))
    {
        const QString front = probes_.frontApp ? probes_.frontApp() : QString();

        if (front.isEmpty() || !containsAny(front, list))
            return false;

        detail = front;

        return true;
    }

    if (when == QLatin1String("mic-in-use") || when == QLatin1String("camera-in-use"))
    {
        const QStringList apps = when == QLatin1String("mic-in-use") ? (probes_.micApps ? probes_.micApps() : QStringList()) : (probes_.cameraApps ? probes_.cameraApps() : QStringList());

        for (const QString &app : apps)
            if (list.isEmpty() || containsAny(app, list))
            {
                detail = app;

                return true;
            }

        return false;
    }

    if (when == QLatin1String("cpu-above"))
    {
        const double cpu = probes_.cpu ? probes_.cpu() : -1;

        if (cpu < (std::isnan(value) ? 85 : value))
            return false;

        detail = QStringLiteral("CPU %1%").arg(qRound(cpu));

        return true;
    }

    if (when == QLatin1String("cpu-temp-above"))
    {
        const double temp = probes_.cpuTemp ? probes_.cpuTemp() : -1;

        if (temp < 0 || temp < (std::isnan(value) ? 85 : value))
            return false;

        detail = QStringLiteral("CPU %1 °C").arg(qRound(temp));

        return true;
    }

    if (when == QLatin1String("phone-battery-temp-above"))
    {
        const std::optional<PhoneBattery::Report> report = probes_.phone ? probes_.phone() : std::nullopt;

        // Solo cuenta un informe reciente: un teléfono que se fue no se queda «caliente» con su última lectura.
        if (!report || report->temp < 0 || probes_.clock().toMSecsSinceEpoch() - report->at >= PhoneBattery::FreshMs || report->temp < (std::isnan(value) ? 40 : value))
            return false;

        detail = QStringLiteral("Phone battery %1 °C").arg(qRound(report->temp));

        return true;
    }

    if (when == QLatin1String("idle"))
    {
        const double minutes = std::isnan(value) ? 5 : value;

        if (!probes_.idleSeconds || probes_.idleSeconds() < minutes * 60)
            return false;

        detail = QStringLiteral("away for %1 min").arg(qRound(minutes));

        return true;
    }

    if (when == QLatin1String("time"))
    {
        if (!inWindow(match, probes_.clock().time()))
            return false;

        detail = match;

        return true;
    }

    if (when == QLatin1String("battery-low"))
    {
        const double limit = std::isnan(value) ? 20 : value;

        for (const QJsonValue &device : probes_.batteries ? probes_.batteries() : QJsonArray())
        {
            const QJsonObject item = device.toObject();
            const QString name = item.value(QStringLiteral("name")).toString();

            if (item.value(QStringLiteral("level")).toInt(100) <= limit && !item.value(QStringLiteral("charging")).toBool() && (list.isEmpty() || containsAny(name, list)))
            {
                detail = QStringLiteral("%1 %2%").arg(name).arg(item.value(QStringLiteral("level")).toInt());

                return true;
            }
        }

        return false;
    }

    if (when == QLatin1String("push"))
    {
        const QString op = rule.value(QStringLiteral("op")).toString();
        const QString arg = rule.value(QStringLiteral("arg")).toString();

        if (op == QLatin1String("stale"))
        {
            if (match.isEmpty())
                return false;

            return stale(match, push_.get(match).at, arg, probes_.clock().toMSecsSinceEpoch(), startedAt_, detail);
        }

        const PushStore::Item item = push_.get(match);

        if (match.isEmpty() || item.data.isUndefined())
            return false;

        if (!op.isEmpty() && op != QLatin1String("on"))
        {
            if (!compare(item.data, op, arg))
                return false;

            detail = textOf(item.data.isObject() && item.data.toObject().contains(QStringLiteral("value")) ? item.data.toObject().value(QStringLiteral("value")) : item.data);

            return true;
        }

        // `{"value": "off", ...}` se juzga por su valor, como lo lee un atajo de encendido.
        const QJsonValue v = item.data.isObject() && item.data.toObject().contains(QStringLiteral("value")) ? item.data.toObject().value(QStringLiteral("value")) : item.data;
        bool truthy = false;

        if (v.isBool())
            truthy = v.toBool();
        else if (v.isDouble())
            truthy = v.toDouble() != 0;
        else if (v.isString())
            truthy = !v.toString().isEmpty() && !QStringList({"0", "false", "off", "no"}).contains(v.toString().toLower());
        else if (v.isObject() || v.isArray())
            truthy = true;

        if (!truthy)
            return false;

        detail = textOf(item.data);

        return true;
    }

    return false;
}

void RuleEngine::doAction(const QJsonObject &rule, const QString &detail)
{
    const QString then = rule.value(QStringLiteral("then")).toString();
    const QString id = rule.value(QStringLiteral("id")).toString();
    const QString name = rule.value(QStringLiteral("name")).toString();
    const bool whileActive = rule.value(QStringLiteral("whileActive")).toBool(true);
    const QString level = rule.value(QStringLiteral("level")).toString();

    if (then == QLatin1String("goto") && !rule.value(QStringLiteral("page")).toString().trimmed().isEmpty())
    {
        QJsonObject data{{"page", rule.value(QStringLiteral("page")).toString()}, {"rule", id}, {"hold", whileActive}, {"detail", detail}, {"priority", rule.value(QStringLiteral("priority")).toInt(5)}};

        if (!name.isEmpty())
            data[QStringLiteral("name")] = name;

        if (rule.contains(QStringLiteral("countdownSec")) && !rule.value(QStringLiteral("countdownSec")).isNull())
            data[QStringLiteral("countdown")] = rule.value(QStringLiteral("countdownSec"));

        push_.publish(QStringLiteral("goto"), data);
    }
    else if (then == QLatin1String("notify"))
    {
        QString text = rule.value(QStringLiteral("text")).toString();

        text = text.trimmed().isEmpty() ? detail : text.replace(QLatin1String("{detail}"), detail);

        QJsonObject data{{"title", name.isEmpty() ? QStringLiteral("PhoneBox") : name}, {"text", text}, {"level", level.isEmpty() ? QStringLiteral("info") : level}, {"wake", level == QLatin1String("warn") || level == QLatin1String("error")}};

        if (rule.value(QStringLiteral("sound")).toBool())
            data[QStringLiteral("sound")] = true;

        push_.publish(QStringLiteral("notify"), data);
    }
    else if (then == QLatin1String("push") && PushStore::validKey(rule.value(QStringLiteral("key")).toString()))
    {
        QString value = rule.value(QStringLiteral("pushValue")).toString(QStringLiteral("true"));

        value.replace(QLatin1String("{detail}"), detail);
        push_.set(rule.value(QStringLiteral("key")).toString(), parseValue(value));
    }
    else if (then == QLatin1String("shortcut") && !rule.value(QStringLiteral("shortcut")).toString().trimmed().isEmpty() && actions_.runShortcut)
    {
        const QString shortcut = rule.value(QStringLiteral("shortcut")).toString();

        // Un atajo de encendido que ya está encendido no se vuelve a pulsar: se apagaría.
        if (whileActive && actions_.shortcutState && actions_.shortcutState(shortcut).value_or(false))
            return;

        const QString error = actions_.runShortcut(shortcut);

        if (!error.isEmpty())
            qWarning().noquote() << "[" CLASS_NAME "]" << QStringLiteral("regla %1: %2").arg(id, error);
    }

    // `night` no tiene evento: el teléfono muestra la pantalla de noche mientras la regla está en la lista de activas.
}

int RuleEngine::sustainSec(const QJsonObject &rule)
{
    if (rule.value(QStringLiteral("forSec")).toInt() > 0)
        return rule.value(QStringLiteral("forSec")).toInt();

    const QString when = rule.value(QStringLiteral("when")).toString();

    return when == QLatin1String("cpu-above") || when == QLatin1String("cpu-temp-above") ? CpuSustainSec : 0;
}

void RuleEngine::undo(const QJsonObject &rule)
{
    const QString then = rule.value(QStringLiteral("then")).toString();
    const QString id = rule.value(QStringLiteral("id")).toString();

    if (then == QLatin1String("goto"))
    {
        push_.publish(QStringLiteral("back"), QJsonObject{{"rule", id}});
    }
    else if (then == QLatin1String("push") && !rule.value(QStringLiteral("key")).toString().trimmed().isEmpty())
    {
        push_.remove(rule.value(QStringLiteral("key")).toString());
    }
    else if (then == QLatin1String("shortcut") && actions_.runShortcut)
    {
        const QString shortcut = rule.value(QStringLiteral("shortcut")).toString();

        // Si el atajo no es de encendido, o ya está apagado, no hay nada que deshacer.
        if (!actions_.shortcutState || actions_.shortcutState(shortcut) != std::optional<bool>(true))
            return;

        // Otra regla «mientras dure» que mantiene el mismo atajo encendido: solo la última en terminar lo apaga.
        for (const State &other : states_)
            if (other.active && other.rule != rule && other.rule.value(QStringLiteral("whileActive")).toBool(true) && other.rule.value(QStringLiteral("then")).toString() == QLatin1String("shortcut") && other.rule.value(QStringLiteral("shortcut")).toString() == shortcut)
                return;

        const QString error = actions_.runShortcut(shortcut);

        if (!error.isEmpty())
            qWarning().noquote() << "[" CLASS_NAME "]" << QStringLiteral("regla %1: no se pudo volver a apagar %2: %3").arg(id, shortcut, error);
    }
}
