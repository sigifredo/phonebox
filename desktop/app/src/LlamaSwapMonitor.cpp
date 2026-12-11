

// own
#include <LlamaSwapMonitor.hpp>

// qt
#include <algorithm>
#include <climits>
#include <cmath>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrlQuery>

#define CLASS_NAME "LlamaSwapMonitor"
#define PHONEBOX_DEBUG() qDebug().noquote() << "[" CLASS_NAME "]"

namespace
{
    constexpr int MaxLineChars = 64 * 1024;
    constexpr qint64 StreamLifetimeMs = 10LL * 60 * 1000;

    qint64 now() { return QDateTime::currentMSecsSinceEpoch(); }

    std::optional<qint64> whole(const QJsonObject &object, const char *key)
    {
        const QJsonValue value = object.value(QLatin1String(key));

        return value.isDouble() ? std::optional<qint64>(static_cast<qint64>(value.toDouble())) : std::nullopt;
    }

    std::optional<qint64> rowId(const QJsonObject &entry) { return whole(entry, "id"); }

    std::optional<double> tpsOf(const QJsonObject &entry)
    {
        const QJsonValue value = entry.value(QStringLiteral("tokens")).toObject().value(QStringLiteral("tokens_per_second"));

        return value.isDouble() && std::isfinite(value.toDouble()) ? std::optional<double>(value.toDouble()) : std::nullopt;
    }

    QDateTime timestampOf(const QJsonObject &entry)
    {
        const QDateTime date = QDateTime::fromString(entry.value(QStringLiteral("timestamp")).toString(), Qt::ISODateWithMs);

        return date.isValid() ? date.toLocalTime() : QDateTime();
    }

    QString idOf(const QJsonValue &id)
    {
        if (id.isString())
            return id.toString();

        return id.isDouble() ? QString::number(static_cast<qint64>(id.toDouble())) : QString();
    }

    /// @brief Una petición del enrutador, o nada si está mal formada (que descarta la entrada, no la lista).
    std::optional<LlamaSwapMonitor::Inflight> entry(const QJsonValue &value)
    {
        const QJsonObject object = value.toObject();
        const QString id = idOf(object.value(QStringLiteral("id")));

        if (id.isEmpty())
            return std::nullopt;

        // Ausente es 0 (el enrutador omite lo que aún no llenó); presente pero no entero es mala forma.
        const auto count = [&object](const char *key) -> std::optional<qint64> {
            if (!object.contains(QLatin1String(key)))
                return 0;

            const QJsonValue v = object.value(QLatin1String(key));

            return v.isDouble() ? std::optional<qint64>(static_cast<qint64>(v.toDouble())) : std::nullopt;
        };
        const std::optional<qint64> elapsed = count("elapsed_ms");
        const std::optional<qint64> bytes = count("resp_bytes");

        if (!elapsed || !bytes)
            return std::nullopt;

        return LlamaSwapMonitor::Inflight{*elapsed, id, object.value(QStringLiteral("model")).toString(), object.value(QStringLiteral("req_path")).toString(), *bytes};
    }
} // namespace

LlamaSwapMonitor::LlamaSwapMonitor(std::function<QJsonObject()> config, QObject *parent)
    : QObject(parent)
    , config_(std::move(config))
{
    poll_.setSingleShot(true);
    streamTimer_.setSingleShot(true);

    connect(&poll_, &QTimer::timeout, this, &LlamaSwapMonitor::refresh);
    connect(&streamTimer_, &QTimer::timeout, this, &LlamaSwapMonitor::startStream);

    // Un cambio de dirección se nota cada segundo (leer los ajustes solo mira la fecha del archivo).
    auto *watcher = new QTimer(this);

    watcher->setInterval(1000);

    connect(watcher, &QTimer::timeout, this, &LlamaSwapMonitor::watch);

    watcher->start();
    refresh();
    startStream();
}

std::pair<LlamaSwapMonitor::Activity, bool> LlamaSwapMonitor::activityFrom(const QList<QJsonObject> &pages, const QDateTime &day)
{
    Activity activity;
    bool complete = true;
    bool sawOlder = false;
    bool newestRead = false;
    qint64 input = 0;
    qint64 output = 0;
    int inDay = 0;
    qint64 seen = 0;
    QSet<qint64> ids;
    std::optional<qint64> newestId;
    std::optional<int> total;

    if (!pages.isEmpty() && pages.first().value(QStringLiteral("total")).isDouble() && pages.first().value(QStringLiteral("total")).toInt() >= 0)
        total = pages.first().value(QStringLiteral("total")).toInt();

    for (int p = 0; p < pages.size(); ++p)
    {
        const QJsonArray data = pages[p].value(QStringLiteral("data")).toArray();

        if (!pages[p].value(QStringLiteral("data")).isArray())
        {
            complete = false;

            break;
        }

        if (p == 0)
            for (const QJsonValue &value : data)
                if (const auto id = rowId(value.toObject()); id && (!newestId || *id > *newestId))
                    newestId = id;

        int skipped = 0;

        for (const QJsonValue &value : data)
        {
            if (!value.isObject())
            {
                ++skipped;

                continue;
            }

            const QJsonObject row = value.toObject();

            // El enrutador pagina por desplazamiento, lo más nuevo primero: las peticiones que terminan entre dos páginas empujan filas de una a la siguiente. Se
            // cuentan una vez, y las que llegaron después del inicio (con id mayor) se dejan fuera.
            if (const auto id = rowId(row); id && ((p > 0 && newestId && *id > *newestId) || ids.contains(*id)))
            {
                ++skipped;

                continue;
            }
            else if (id)
            {
                ids.insert(*id);
            }

            if (!newestRead)
            {
                newestRead = true;
                activity.tps = tpsOf(row);
            }

            const QDateTime ts = timestampOf(row);

            if (ts.isValid())
            {
                if (!activity.lastRequestAt.isValid() || ts > activity.lastRequestAt)
                    activity.lastRequestAt = ts;

                // El rango del día ya debería excluir el de ayer; la guarda es por un enrutador que lo ignora. Lo más nuevo va primero: la primera más antigua
                // termina el recorrido.
                if (ts < day)
                {
                    sawOlder = true;

                    break;
                }
            }

            ++inDay;
            input += whole(row.value(QStringLiteral("tokens")).toObject(), "input_tokens").value_or(0);
            output += whole(row.value(QStringLiteral("tokens")).toObject(), "output_tokens").value_or(0);
        }

        if (sawOlder)
            break;

        seen += data.size() - skipped;

        if (total)
        {
            if (seen >= *total)
                break;

            if (data.isEmpty())
            {
                complete = false;

                break;
            }
        }
        else if (data.isEmpty())
        {
            break;
        }

        // Se acabaron las páginas recibidas sin llegar al total: el recuento no es completo.
        if (p == pages.size() - 1)
            complete = false;
    }

    if (sawOlder)
        activity.requests = complete ? std::optional<int>(inDay) : std::nullopt;
    else
        activity.requests = total ? total : (complete ? std::optional<int>(inDay) : std::nullopt);

    if (complete)
    {
        activity.inputTokens = input;
        activity.outputTokens = output;
    }

    return {activity, complete};
}

void LlamaSwapMonitor::applyInflightEvent(const QByteArray &payload)
{
    const QJsonObject root = QJsonDocument::fromJson(payload).object();

    if (root.isEmpty())
        return;

    const QString operation = root.value(QStringLiteral("operation")).toString();
    const qint64 at = now();

    const auto add = [this, at](const Inflight &request) {
        // Volver a recibir la misma petición conserva su inicio: solo la primera vez lo fija.
        if (!firstSeen_.contains(request.id))
            firstSeen_.insert(request.id, at - request.elapsedMs);

        inflight_.append(request);
    };

    if (operation == QLatin1String("snapshot"))
    {
        // Una instantánea sin lista de peticiones está mal formada: se conserva la lista viva. Una lista vacía sí la reemplaza.
        if (!root.value(QStringLiteral("requests")).isArray())
            return;

        inflight_.clear();
        firstSeen_.clear();

        for (const QJsonValue &value : root.value(QStringLiteral("requests")).toArray())
            if (const auto request = entry(value))
                add(*request);
    }
    else if (operation == QLatin1String("upsert"))
    {
        if (const auto request = entry(root.value(QStringLiteral("request"))))
        {
            inflight_.erase(std::remove_if(inflight_.begin(), inflight_.end(), [&request](const Inflight &r) { return r.id == request->id; }), inflight_.end());
            add(*request);
        }
    }
    else if (operation == QLatin1String("remove"))
    {
        const QString gone = idOf(root.value(QStringLiteral("id")));

        if (!gone.isEmpty())
        {
            inflight_.erase(std::remove_if(inflight_.begin(), inflight_.end(), [&gone](const Inflight &r) { return r.id == gone; }), inflight_.end());
            firstSeen_.remove(gone);
        }
    }
}

bool LlamaSwapMonitor::hasAddress() const { return url().isValid() && !url().isEmpty() && (url().scheme() == QLatin1String("http") || url().scheme() == QLatin1String("https")); }

QList<LlamaSwapMonitor::Inflight> LlamaSwapMonitor::inflight() const
{
    const qint64 at = now();
    QList<Inflight> rows;

    for (const Inflight &request : inflight_)
    {
        const qint64 since = firstSeen_.value(request.id, at);

        // Una petición que lleva más de una hora está abandonada.
        if (at - since > MaxInflightAgeMs)
            continue;

        Inflight row = request;

        row.elapsedMs = qBound<qint64>(0, at - since, static_cast<qint64>(INT_MAX));
        rows.append(row);
    }

    return rows;
}

QJsonObject LlamaSwapMonitor::json() const
{
    // Una dirección sin respuesta todavía se distingue de una sin dirección, para que el widget diga «cargando» o «pon la dirección».
    if (!published_ || !hasAddress())
        return QJsonObject{{"connected", false}, {"configured", hasAddress()}, {"error", QJsonValue(QJsonValue::Null)}};

    QJsonArray rows;
    QList<Inflight> live;

    if (connected_)
        live = inflight();

    // Solo sale lo que muestra el widget: de cada petición el id, el modelo y cuánto lleva; nunca la ruta ni los bytes.
    for (const Inflight &request : live)
        rows.append(QJsonObject{{"id", request.id}, {"model", request.model}, {"elapsedMs", static_cast<double>(request.elapsedMs)}});

    const auto optional = [](const std::optional<qint64> &value) { return value ? QJsonValue(static_cast<double>(*value)) : QJsonValue(QJsonValue::Null); };

    return QJsonObject{
        {"connected", connected_},
        {"error", error_.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(error_)},
        {"version", version_.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(version_)},
        {"loadedModels", QJsonArray::fromStringList(loaded_)},
        {"genTps", activity_.tps ? QJsonValue(*activity_.tps) : QJsonValue(QJsonValue::Null)},
        {"todayRequests", activity_.requests ? QJsonValue(*activity_.requests) : QJsonValue(QJsonValue::Null)},
        {"todayInputTokens", optional(activity_.inputTokens)},
        {"todayOutputTokens", optional(activity_.outputTokens)},
        {"lastRequestAt", activity_.lastRequestAt.isValid() ? QJsonValue(activity_.lastRequestAt.toString(Qt::ISODateWithMs)) : QJsonValue(QJsonValue::Null)},
        {"inflight", static_cast<int>(live.size())},
        {"inflightRequests", rows},
    };
}

QStringList LlamaSwapMonitor::loadedModels(const QJsonObject &reply)
{
    QStringList list;

    for (const QJsonValue &value : reply.value(QStringLiteral("data")).toArray())
    {
        const QJsonObject model = value.toObject();

        if (model.value(QStringLiteral("status")).toObject().value(QStringLiteral("value")).toString() == QLatin1String("loaded") && model.value(QStringLiteral("id")).isString())
            list.append(model.value(QStringLiteral("id")).toString());
    }

    return list;
}

void LlamaSwapMonitor::refreshNow() { refresh(); }

void LlamaSwapMonitor::fetch(const QUrl &base, const QString &path, int generation, std::function<void(std::optional<QJsonObject>)> done)
{
    QNetworkRequest request(base.resolved(QUrl(path)));

    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PhoneBox/") + QStringLiteral(PHONEBOX_VERSION));
    request.setTransferTimeout(8000);

    QNetworkReply *reply = network_.get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, done = std::move(done)] {
        reply->deleteLater();

        // Una consulta retirada (la dirección cambió) no publica nada.
        if (generation != generation_)
            return;

        if (reply->error() != QNetworkReply::NoError || reply->bytesAvailable() > 1024 * 1024)
        {
            done(std::nullopt);

            return;
        }

        const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());

        done(document.isObject() ? std::optional<QJsonObject>(document.object()) : std::nullopt);
    });
}

void LlamaSwapMonitor::offline()
{
    // Un enrutador que ya no contesta está fuera de línea, diga lo que diga el flujo: un equipo apagado no manda cierre.
    connected_ = false;
    error_ = QStringLiteral("offline");
    version_.clear();
    loaded_.clear();
    activity_ = Activity();
    inflight_.clear();
    firstSeen_.clear();
    published_ = true;

    if (events_)
        events_->abort();
}

void LlamaSwapMonitor::readActivity(const QUrl &base, int generation, int page, QList<QJsonObject> pages, std::function<void(QList<QJsonObject>)> done)
{
    const QDateTime midnight(QDate::currentDate(), QTime(0, 0));
    const QString from = QString::fromUtf8(QUrl::toPercentEncoding(midnight.toString(Qt::ISODate)));

    fetch(base, QStringLiteral("api/metrics/activity?start=%1&limit=%2&page=%3").arg(from).arg(ActivityWindow).arg(page), generation, [this, base, generation, page, pages, done](std::optional<QJsonObject> reply) mutable {
        if (!reply)
        {
            // Una página que no llegó deja el recuento incompleto.
            pages.append(QJsonObject());
            done(pages);

            return;
        }

        pages.append(*reply);

        const auto [activity, complete] = activityFrom(pages, QDateTime(QDate::currentDate(), QTime(0, 0)));

        Q_UNUSED(activity)

        // Seguir mientras falten filas y haya páginas.
        const int total = reply->value(QStringLiteral("total")).isDouble() ? pages.first().value(QStringLiteral("total")).toInt(-1) : -1;
        const QJsonArray data = reply->value(QStringLiteral("data")).toArray();
        qint64 counted = 0;

        for (const QJsonObject &p : pages)
            counted += p.value(QStringLiteral("data")).toArray().size();

        const bool more = complete ? false : (!data.isEmpty() && page < MaxActivityPages && (total < 0 || counted < total));

        if (more)
            readActivity(base, generation, page + 1, pages, done);
        else
            done(pages);
    });
}

void LlamaSwapMonitor::refresh()
{
    const QUrl base = url();

    if (!hasAddress())
    {
        // Sin dirección válida el teléfono no debe seguir viendo las peticiones del último enrutador como en curso.
        ++generation_;
        published_ = false;
        inflight_.clear();
        firstSeen_.clear();
        lastUrl_ = QUrl();

        if (events_)
            events_->abort();

        poll_.start(qBound(10, config_().value(QStringLiteral("llamaSwap")).toObject().value(QStringLiteral("refreshSeconds")).toInt(60), 3600) * 1000);

        return;
    }

    if (lastUrl_.isValid() && lastUrl_ != base)
    {
        // Una dirección nueva es un enrutador nuevo: la lista, el flujo y la instantánea del anterior no valen.
        ++generation_;
        inflight_.clear();
        firstSeen_.clear();
        published_ = false;

        if (events_)
            events_->abort();
    }

    lastUrl_ = base;

    const int generation = generation_;

    poll_.start(qBound(10, config_().value(QStringLiteral("llamaSwap")).toObject().value(QStringLiteral("refreshSeconds")).toInt(60), 3600) * 1000);

    fetch(base, QStringLiteral("api/version"), generation, [this, base, generation](std::optional<QJsonObject> version) {
        if (!version)
        {
            offline();

            return;
        }

        fetch(base, QStringLiteral("v1/models"), generation, [this, base, generation, version](std::optional<QJsonObject> models) {
            readActivity(base, generation, 1, {}, [this, generation, version, models](QList<QJsonObject> pages) {
                if (generation != generation_)
                    return;

                const bool failed = std::any_of(pages.begin(), pages.end(), [](const QJsonObject &p) { return !p.value(QStringLiteral("data")).isArray(); });
                const QDateTime day(QDate::currentDate(), QTime(0, 0));

                connected_ = true;
                error_.clear();
                version_ = version->value(QStringLiteral("version")).toString();
                loaded_ = models ? loadedModels(*models) : QStringList();
                activity_ = pages.isEmpty() || (failed && pages.size() == 1) ? Activity() : activityFrom(pages, day).first;
                published_ = true;
            });
        });
    });
}

void LlamaSwapMonitor::startStream()
{
    const QUrl base = url();

    if (!hasAddress())
    {
        streamTimer_.start(streamBackoffMs_);

        return;
    }

    QNetworkRequest request(base.resolved(QUrl(QStringLiteral("api/events"))));

    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PhoneBox/") + QStringLiteral(PHONEBOX_VERSION));
    request.setRawHeader("Accept", "text/event-stream");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);

    QNetworkReply *reply = network_.get(request);
    auto buffer = QSharedPointer<QByteArray>::create();
    const int generation = generation_;

    events_ = reply;

    // El flujo es largo por diseño: se cierra a los diez minutos y se vuelve a abrir.
    QTimer::singleShot(StreamLifetimeMs, reply, [reply] { reply->abort(); });

    connect(reply, &QNetworkReply::readyRead, this, [this, reply, buffer, generation] {
        if (generation != generation_)
        {
            reply->abort();

            return;
        }

        // Un proxy o una web que contesta 200 a cualquier ruta no es un flujo de eventos: no se toma como conexión sana.
        if (!reply->header(QNetworkRequest::ContentTypeHeader).toString().startsWith(QStringLiteral("text/event-stream"), Qt::CaseInsensitive))
        {
            reply->abort();

            return;
        }

        streamBackoffMs_ = 1000;
        buffer->append(reply->readAll());

        qsizetype newline;

        while ((newline = buffer->indexOf('\n')) >= 0)
        {
            QByteArray line = buffer->left(newline);

            buffer->remove(0, newline + 1);

            if (line.endsWith('\r'))
                line.chop(1);

            if (line.size() > MaxLineChars || !line.startsWith("data:"))
                continue;

            const QJsonObject root = QJsonDocument::fromJson(line.mid(5).trimmed()).object();

            if (root.value(QStringLiteral("type")).toString() != QLatin1String("inflight"))
                continue;

            const QJsonValue data = root.value(QStringLiteral("data"));

            if (data.isString())
                applyInflightEvent(data.toString().toUtf8());
            else if (data.isObject())
                applyInflightEvent(QJsonDocument(data.toObject()).toJson(QJsonDocument::Compact));
        }

        // Una línea sin fin que crece sin parar no se guarda.
        if (buffer->size() > MaxLineChars)
            buffer->clear();
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();

        // Sin flujo nadie enviará los eventos de retirada: las filas del último se sueltan.
        inflight_.clear();
        firstSeen_.clear();
        streamTimer_.start(streamBackoffMs_);
        streamBackoffMs_ = qMin(streamBackoffMs_ * 2, 30000);
    });
}

QUrl LlamaSwapMonitor::url() const
{
    // Los ajustes conservan la barra final si la dirección lleva ruta, y las rutas relativas (api/version, api/events) se resuelven bajo ella.
    return QUrl(config_().value(QStringLiteral("llamaSwap")).toObject().value(QStringLiteral("url")).toString().trimmed());
}

void LlamaSwapMonitor::watch()
{
    const QUrl current = hasAddress() ? url() : QUrl();

    if (current == lastUrl_)
        return;

    // Una dirección nueva se consulta ya, no cuando toque el siguiente sondeo (que puede estar a una hora).
    refresh();

    if (events_)
        events_->abort();
}
