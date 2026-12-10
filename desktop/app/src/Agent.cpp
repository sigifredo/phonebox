

// own
#include <Agent.hpp>
#include <AppPaths.hpp>
#include <FeedProxy.hpp>
#include <Lan.hpp>
#include <LooseJson.hpp>
#include <PcApi.hpp>
#include <Shortcuts.hpp>
#include <ShortcutValues.hpp>
#include <WakeOnLan.hpp>
#include <WebhookApi.hpp>

// qt
#include <QDateTime>
#include <QFile>
#include <QHostInfo>
#include <QJsonArray>

#define CLASS_NAME "Agent"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"
#define PHONEBOX_WARNING() qWarning().noquote() << "[" CLASS_NAME "]"

namespace
{
    /// @brief Un teléfono que no está por USB cuenta como conectado mientras su flujo siga abierto, y unos segundos después.
    constexpr qint64 PhoneSeenMs = 15000;

    QJsonValue readResource(const QString &name)
    {
        QFile file(QStringLiteral(":/assets/") + name);

        if (!file.open(QIODevice::ReadOnly))
            return QJsonArray();

        const QJsonDocument document = LooseJson::parse(file.readAll());

        return document.isArray() ? QJsonValue(document.array()) : QJsonValue(document.object());
    }
} // namespace

Agent::Agent(int port, QObject *parent)
    : QObject(parent)
    , clipboard_([this] { return PcApi::clipboardRecording(config_); })
    , config_(AppPaths::configPath())
    , port_(port)
    , push_(AppPaths::configDir() + QStringLiteral("/data.json"))
{
}

Agent::~Agent() { stop(); }

const AdbReverse &Agent::adb() const { return *adb_; }

ConfigStore &Agent::config() { return config_; }

int Agent::lanPort() const { return lanPort_; }

PairingCodes &Agent::pairing() { return pairing_; }

PairingApi::Context Agent::pairingContext() const
{
    PairingApi::Context context;

    context.active = lanPort_ > 0;
    context.fingerprint = identity_.fingerprint();
    context.hosts = Lan::addresses();
    context.lan = config_.get().value(QStringLiteral("lan")).toObject();
    context.macs = WakeOnLan::localMacs();
    context.pc = QHostInfo::localHostName();
    context.port = lanPort_ > 0 ? lanPort_ : lanConfiguredPort_ > 0 ? lanConfiguredPort_ : context.lan.value(QStringLiteral("port")).toInt(8766);
    context.portProblem = lanPortProblem_;
    context.usbPort = usb_ ? usb_->port() : 0;
    context.version = QStringLiteral(PHONEBOX_VERSION);

    return context;
}

bool Agent::phoneConnected() const { return !via().isEmpty(); }

int Agent::port() const { return port_; }

QString Agent::start()
{
    config_.persistGenerated();

    identity_ = TlsIdentity::loadOrCreate(AppPaths::configDir());

    if (!identity_.isValid())
        return QStringLiteral("no se pudo crear el certificado TLS");

    auto handler = [this](const HttpRequest &request, HttpResponder responder) { handle(request, responder); };

    local_ = std::make_unique<HttpServer>(handler);

    if (!local_->listen(QHostAddress::LocalHost, static_cast<quint16>(port_)))
        return QStringLiteral("el puerto %1 no está libre: %2").arg(port_).arg(local_->errorString());

    const QSslConfiguration tls = identity_.configuration();

    usbServer_ = std::make_unique<HttpServer>(handler);

    if (!usbServer_->listen(QHostAddress::LocalHost, 0, &tls))
        return QStringLiteral("no se pudo abrir el puerto del teléfono: %1").arg(usbServer_->errorString());

    usb_ = std::make_unique<UsbLink>(usbServer_->port(), identity_.fingerprint());

    const QJsonObject lan = config_.get().value(QStringLiteral("lan")).toObject();

    if (lan.value(QStringLiteral("enabled")).toBool())
    {
        wifi_ = std::make_unique<HttpServer>(handler);

        lanConfiguredPort_ = lan.value(QStringLiteral("port")).toInt(8766);

        if (wifi_->listen(QHostAddress::AnyIPv4, static_cast<quint16>(lanConfiguredPort_), &tls))
        {
            lanPort_ = wifi_->port();
        }
        else
        {
            PHONEBOX_WARNING() << "Wi-Fi apagado: el puerto" << lan.value(QStringLiteral("port")).toInt() << "no se pudo abrir:" << wifi_->errorString();
            lanPortProblem_ = QStringLiteral("port %1 could not be opened: %2").arg(lanConfiguredPort_).arg(wifi_->errorString());
            wifi_.reset();
        }
    }

    gate_ = std::make_unique<RequestGate>(port_, QStringList{QStringLiteral("http://127.0.0.1:%1").arg(port_), QStringLiteral("http://localhost:%1").arg(port_)}, *usb_, lanPort_, config_);

    PHONEBOX_INFO() << "agente" << PHONEBOX_VERSION << "en el puerto" << port_;
    // La línea que lee tools/smoke-agent.py.
    PHONEBOX_INFO() << "phone USB port" << usb_->port();

    monitor_.start();

    adb_ = std::make_unique<AdbReverse>(config_, *usb_);
    connect(adb_.get(), &AdbReverse::stateChanged, this, [this] { PHONEBOX_INFO() << "estado:" << adb_->status(); });
    adb_->start();

    return {};
}

void Agent::stop()
{
    if (adb_)
        adb_->stop();

    wifi_.reset();
    usbServer_.reset();
    local_.reset();
}

int Agent::usbPort() const { return usb_ ? usb_->port() : 0; }

QString Agent::via() const
{
    if (adb_ && adb_->connected())
        return QStringLiteral("USB");

    return QDateTime::currentMSecsSinceEpoch() - phoneSeenAt_ < PhoneSeenMs && phoneSeenAt_ > 0 ? QStringLiteral("Wi-Fi") : QString();
}

QJsonObject Agent::catalog() const
{
    return QJsonObject{{"cols", ConfigStore::Cols}, {"rows", 6}, {"maxRows", ConfigStore::MaxRows}, {"widgets", readResource(QStringLiteral("widgets.json"))}, {"templates", readResource(QStringLiteral("templates.json"))}};
}

void Agent::handle(const HttpRequest &request, HttpResponder responder)
{
    HttpRequest routed = request;

    // La página del panel en un navegador llama a /agent/api/..., igual que el teléfono; en el puerto local es simplemente /api/...
    if (routed.localPort == port_ && Lan::underPath(routed.path, QStringLiteral("/agent/api")))
        routed.path = routed.path.mid(QStringLiteral("/agent").size());

    const RequestGate::Decision decision = gate_->check(routed);

    if (decision.status != 0)
    {
        responder.send(HttpResponse::empty(decision.status));

        return;
    }

    // Cualquier petición de la app muestra que el teléfono está: una app con el flujo abierto no consulta nada.
    if (routed.headers.contains(QStringLiteral("x-phonebox-app")))
        phoneSeenAt_ = QDateTime::currentMSecsSinceEpoch();

    if (routed.headers.contains(QStringLiteral("x-phonebox-device")))
        phones_.touch(routed.header(QStringLiteral("x-phonebox-device")), routed.header(QStringLiteral("x-phonebox-model")), routed.localPort == usb_->port() ? QStringLiteral("USB") : routed.localPort == port_ ? QStringLiteral("local") : QStringLiteral("Wi-Fi"));

    // Un flujo sigue abierto: lo atiende su propio objeto, que se destruye al cerrarse la conexión.
    if (routed.method == QLatin1String("GET") && Lan::underPath(routed.path, QStringLiteral("/api/stream")))
    {
        new EventStream(routed, responder, push_, *gate_, [this](const QString &device) { return stateJson(device); }, this);

        return;
    }

    // El proxy de feeds espera a la red: responde cuando termina, sin bloquear al resto.
    if (routed.method == QLatin1String("GET") && routed.path.compare(QStringLiteral("/api/proxy"), Qt::CaseInsensitive) == 0)
    {
        FeedProxy::fetch(routed.queryValue(QStringLiteral("url")), [responder](HttpResponse response) mutable { responder.send(response); }, this);

        return;
    }

    responder.send(route(routed));
}

QJsonObject Agent::info() const
{
    const QString via = this->via();

    return QJsonObject{
        {"version", QStringLiteral(PHONEBOX_VERSION)},
        {"os", AppPaths::os()},
        {"sensors", QJsonObject{{"lhm", QJsonValue(QJsonValue::Null)}}},
        {"configPath", AppPaths::configPath()},
        {"logPath", AppPaths::logPath()},
        {"adb", adb_->adbPath().isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(adb_->adbPath())},
        {"connected", !via.isEmpty()},
        {"via", via.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(via)},
        {"devices", QJsonArray::fromStringList(adb_->allDevices())},
        {"appMissing", QJsonArray::fromStringList(adb_->missingApp())},
        {"usbProblem", QJsonValue(QJsonValue::Null)},
        {"webviewProblem", QJsonValue(QJsonValue::Null)},
        {"bridgeRefused", false},
    };
}

QJsonArray Agent::phonesJson() const
{
    const QJsonArray configured = config_.get().value(QStringLiteral("phones")).toArray();
    QHash<QString, PhoneRegistry::Seen> seen;
    QStringList ids;

    for (const PhoneRegistry::Seen &phone : phones_.all())
    {
        seen.insert(phone.id, phone);
        ids.append(phone.id);
    }

    for (const QJsonValue &value : configured)
        if (!ids.contains(value.toObject().value(QStringLiteral("id")).toString()))
            ids.append(value.toObject().value(QStringLiteral("id")).toString());

    QList<QJsonObject> items;

    for (const QString &id : ids)
    {
        QJsonObject saved;

        for (const QJsonValue &value : configured)
            if (value.toObject().value(QStringLiteral("id")).toString() == id)
                saved = value.toObject();

        const auto it = seen.constFind(id);

        items.append(QJsonObject{
            {"id", id},
            {"model", it == seen.constEnd() ? QJsonValue(QJsonValue::Null) : QJsonValue(it->model)},
            {"lastSeen", it == seen.constEnd() ? QJsonValue(QJsonValue::Null) : QJsonValue(static_cast<double>(it->lastSeen))},
            {"via", it == seen.constEnd() ? QJsonValue(QJsonValue::Null) : QJsonValue(it->via)},
            {"webView", QJsonValue(QJsonValue::Null)},
            {"viewport", QJsonValue(QJsonValue::Null)},
            {"chromium", QJsonValue(QJsonValue::Null)},
            {"webviewProblem", QJsonValue(QJsonValue::Null)},
            {"name", saved.value(QStringLiteral("name"))},
            {"pages", saved.value(QStringLiteral("pages"))},
        });
    }

    // El más reciente primero; los que no se han visto, al final.
    std::stable_sort(items.begin(), items.end(), [](const QJsonObject &a, const QJsonObject &b) { return a.value(QStringLiteral("lastSeen")).toDouble(0) > b.value(QStringLiteral("lastSeen")).toDouble(0); });

    QJsonArray out;

    for (const QJsonObject &item : items)
        out.append(item);

    return out;
}

HttpResponse Agent::route(const HttpRequest &request)
{
    const QString &path = request.path;
    const QString &method = request.method;
    const bool get = method == QLatin1String("GET") || method == QLatin1String("HEAD");

    if (get && path == QLatin1String("/"))
        return HttpResponse::text(QStringLiteral("PhoneBox agent %1").arg(QStringLiteral(PHONEBOX_VERSION)));

    if (get && path == QLatin1String("/api/info"))
        return HttpResponse::json(info());

    if (get && path == QLatin1String("/api/state"))
    {
        QJsonObject state = stateJson(request.header(QStringLiteral("x-phonebox-device")));

        if (request.query.hasQueryItem(QStringLiteral("ev")))
        {
            QJsonArray events;

            for (const PushStore::Event &event : push_.since(request.queryValue(QStringLiteral("ev")).toLongLong()))
                if (PushStore::reaches(event, request.header(QStringLiteral("x-phonebox-device"))))
                    events.append(PushStore::toJson(event));

            state[QStringLiteral("events")] = events;
        }

        return HttpResponse::json(state);
    }

    if (get && path == QLatin1String("/api/config"))
    {
        // Con un teléfono elegido por nombre, la espera con la pantalla apagada solo vale para ese teléfono y por USB.
        const bool standby = request.localPort == usb_->port() && !config_.deviceSerial().isEmpty() && config_.usesUsbDevice(config_.deviceSerial());

        return HttpResponse::json(QJsonObject{{"version", config_.version()}, {"config", config_.toPublic(standby)}});
    }

    if (get && path == QLatin1String("/api/catalog"))
        return HttpResponse::json(catalog());

    bool paired = false;
    const HttpResponse pairing = PairingApi::handle(request, pairingContext(), pairing_, paired);

    if (paired)
        return pairing;

    bool webhook = false;
    const HttpResponse answer = WebhookApi::handle(request, push_, webhook);

    if (webhook)
        return answer;

    // Lo que todavía no se porta responde vacío, con la forma que espera el panel.
    if (get && path == QLatin1String("/api/phones"))
        return HttpResponse::json(phonesJson());

    if (get && path == QLatin1String("/api/wake/macs"))
        return HttpResponse::json(QJsonObject{{"macs", QJsonArray::fromStringList(WakeOnLan::localMacs())}});

    if (get && path == QLatin1String("/api/approvals"))
        return HttpResponse::json(QJsonObject{{"items", QJsonArray()}, {"now", static_cast<double>(QDateTime::currentMSecsSinceEpoch())}});

    if (get && path == QLatin1String("/api/quotas"))
        return HttpResponse::json(QJsonObject{{"providers", QJsonArray()}, {"overview", QJsonValue(QJsonValue::Null)}});

    PcApi::Context pc{apps_, audio_, clipboard_, config_, media_, processes_};
    bool pcHandled = false;
    const HttpResponse pcAnswer = PcApi::handle(request, pc, pcHandled);

    if (pcHandled)
        return pcAnswer;

    if (method == QLatin1String("POST") && path == QLatin1String("/api/phone/battery"))
        return HttpResponse::empty(200);

    if (method == QLatin1String("POST") && Lan::underPath(path, QStringLiteral("/api/run")) && path.size() > QStringLiteral("/api/run/").size())
        return runShortcut(request, path.mid(QStringLiteral("/api/run/").size()));

    return HttpResponse::error(404, QStringLiteral("not found"));
}

HttpResponse Agent::runShortcut(const HttpRequest &request, const QString &id)
{
    const bool hold = request.queryValue(QStringLiteral("hold")).compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;

    QString number;

    if (request.query.hasQueryItem(QStringLiteral("value")))
    {
        const QJsonObject config = config_.get();
        QJsonObject shortcut;

        for (const QJsonValue &value : config.value(QStringLiteral("shortcuts")).toArray())
            if (value.toObject().value(QStringLiteral("id")).toString() == id)
                shortcut = value.toObject();

        // Un atajo que no existe cae al error de siempre.
        if (!shortcut.isEmpty())
        {
            if (hold)
                return HttpResponse::error(400, QStringLiteral("A long press takes no value."));

            const QString refusal = ShortcutValues::check(shortcut, request.queryValue(QStringLiteral("value")), number);

            if (!refusal.isEmpty())
                return HttpResponse::error(400, refusal);

            if (!ShortcutValues::tryTake(id, QDateTime::currentMSecsSinceEpoch()))
                return HttpResponse::error(429, QStringLiteral("At most %1 values a second for one shortcut.").arg(ShortcutValues::PerSecond));
        }
    }

    const QString error = Shortcuts::run(config_.get(), id, hold, number);

    if (error.isEmpty())
        return HttpResponse::empty(200);

    // Un error puede llevar texto configurado (el comando, la carpeta): el teléfono solo ve un mensaje fijo.
    return HttpResponse::error(500, QStringLiteral("The shortcut failed. The agent log on the computer has the details."));
}

QJsonObject Agent::stateJson(const QString &) const
{
    const QJsonObject config = config_.get();

    return QJsonObject{
        {"update", QJsonValue(QJsonValue::Null)},
        {"ts", static_cast<double>(QDateTime::currentMSecsSinceEpoch())},
        {"host", QHostInfo::localHostName()},
        {"os", AppPaths::os()},
        {"cfgVersion", config_.version()},
        {"pushVersion", static_cast<double>(push_.version())},
        {"evSeq", static_cast<double>(push_.seq())},
        {"events", QJsonArray()},
        {"pc", monitor_.read()},
        {"media", media_.json()},
        {"audio", audio_.json()},
        {"mediaAudio", QJsonValue(QJsonValue::Null)},
        {"ping", QJsonValue(QJsonValue::Null)},
        {"rules", QJsonArray()},
        {"rulesPaused", QJsonValue(QJsonValue::Null)},
        {"privacy", QJsonValue(QJsonValue::Null)},
        {"obs", QJsonValue(QJsonValue::Null)},
        {"toggles", Shortcuts::states(config)},
        {"cycles", QJsonObject()},
        {"phoneMic", QJsonValue(QJsonValue::Null)},
    };
}
