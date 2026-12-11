

// own
#include <Agent.hpp>
#include <AppAudio.hpp>
#include <AppPaths.hpp>
#include <AudioEqualizer.hpp>
#include <AutomationApi.hpp>
#include <BatteryList.hpp>
#include <BridgeApi.hpp>
#include <BridgeEventStream.hpp>
#include <ClaudeHook.hpp>
#include <ClaudeTranscript.hpp>
#include <FeedProxy.hpp>
#include <HomeAssistantSwitch.hpp>
#include <HookApi.hpp>
#include <Lan.hpp>
#include <LooseJson.hpp>
#include <PcApi.hpp>
#include <PhoneBattery.hpp>
#include <Shortcuts.hpp>
#include <ShortcutValues.hpp>
#include <WakeOnLan.hpp>
#include <WebhookApi.hpp>
#include <WorkBuddyHook.hpp>

#include <Trackpad.hpp>

// qt
#include <QDateTime>
#include <QDir>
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
    , approvals_(push_)
    , cameras_(config_)
    , charge_(ChargeGuard::Hooks{{}, [this] { return config_.get().value(QStringLiteral("charge")).toObject(); }, [this](const QString &id) { return Shortcuts::run(config_.get(), id); }, [] { return PhoneBattery::last(); }, [this](const QString &entity, bool on) {
          const QJsonObject ha = config_.get().value(QStringLiteral("homeAssistant")).toObject();

          return HomeAssistantSwitch::turn(ha.value(QStringLiteral("url")).toString(), ha.value(QStringLiteral("token")).toString(), entity, on);
      }})
    , clipboard_([this] { return PcApi::clipboardRecording(config_); })
    , clipboardBridge_(bridgeStream_, [this] { return bridgeSwitch(QStringLiteral("clipboard")); })
    , config_(AppPaths::configPath())
    , copilot_([this] { return ClaudeHook::settingsFrom(config_.get()); }, ClaudeHook::Environment{approvals_, [this] { return desktop_.idleSeconds(); }, [this] { return !via().isEmpty(); }})
    , desktop_()
    , llamaSwap_([this] { return config_.get(); })
    , monitor_(&config_)
    , photos_(config_)
    , port_(port)
    , privacy_([this] { return privacyWanted(); })
    , push_(AppPaths::configDir() + QStringLiteral("/data.json"))
    , radioLogos_(this)
    , rules_(push_, ruleProbes(), ruleActions())
    , sessions_([this] { return config_.get(); })
    , spectrum_(config_)
{
    // Las notificaciones del teléfono solo si el sistema sabe mostrarlas.
    if (NotificationBridge::supported())
        notifications_ = std::make_unique<NotificationBridge>(&clipboardBridge_, [this] { return QPair<bool, bool>(bridgeSwitch(QStringLiteral("notifications")), bridgeSwitch(QStringLiteral("copyCodes"))); }, &NotificationBridge::showWithNotifySend);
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
    context.requests = &pairRequests_;
    context.usbPort = usb_ ? usb_->port() : 0;
    context.version = QStringLiteral(PHONEBOX_VERSION);

    return context;
}

PairRequests &Agent::pairRequests() { return pairRequests_; }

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

    // Solo si el usuario lo permitió: el PC se anuncia en la red y atiende solicitudes de emparejamiento.
    if (lanPort_ > 0 && lan.value(QStringLiteral("discoverable")).toBool())
    {
        beacon_ = std::make_unique<BeaconAnnouncer>(QHostInfo::localHostName(), static_cast<quint16>(lanPort_), identity_.fingerprint());

        const QString problem = beacon_->start();

        if (!problem.isEmpty())
        {
            PHONEBOX_WARNING() << "no se pudo anunciar el PC en la red:" << problem;
            beacon_.reset();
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

    // El ecualizador vuelve tras reiniciar el agente o el servidor de sonido, si estaba encendido y su widget sigue permitiéndolo.
    QTimer::singleShot(2000, this, [this] {
        for (const QJsonObject &widget : config_.widgets(QStringLiteral("equalizer")))
            if (widget.value(QStringLiteral("options")).toObject().value(QStringLiteral("control")).toBool())
            {
                AudioEqualizer::instance().restoreIfWanted();

                return;
            }
    });

    return {};
}

void Agent::stop()
{
    if (adb_)
        adb_->stop();

    beacon_.reset();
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

bool Agent::bridgeSwitch(const QString &name) const { return config_.get().value(QStringLiteral("bridge")).toObject().value(name).toBool(); }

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
        auto *stream = new EventStream(routed, responder, push_, *gate_, [this](const QString &device) { return stateJson(device); }, this);

        connect(&spectrum_, &SpectrumAnalyzer::frameReady, stream, &EventStream::sendSpectrum);
        stream->setWork([this] { return sessions_.workJson(WorkBuddyHook::installed(), config_.get()); });

        return;
    }

    // El flujo del puente: solo mientras el puente de portapapeles esté encendido.
    if (routed.method == QLatin1String("GET") && routed.path == QLatin1String("/api/bridge/stream"))
    {
        if (!bridgeSwitch(QStringLiteral("clipboard")))
        {
            responder.send(HttpResponse::json(QJsonObject{{"error", QStringLiteral("off")}}, 403));

            return;
        }

        new BridgeEventStream(routed, responder, bridgeStream_, *gate_, [this] { return bridgeSwitch(QStringLiteral("clipboard")); }, this);

        return;
    }

    // Los ganchos de los agentes de IA esperan al teléfono: responden cuando este contesta, sin bloquear al resto.
    HookApi::Context hooks{approvals_, config_, copilot_, [this] { return desktop_.idleSeconds(); }, [this] { return !via().isEmpty(); }, port_, ClaudeHook::settingsPath()};

    if (HookApi::handle(routed, responder, hooks))
        return;

    // El trackpad del teléfono: un WebSocket (lo normal) o un POST suelto por mensaje.
    if (routed.path == QLatin1String("/api/trackpad"))
    {
        if (!Trackpad::allowed(config_))
        {
            responder.send(HttpResponse::error(403, QStringLiteral("forbidden")));

            return;
        }

        const QString key = routed.header(QStringLiteral("sec-websocket-key"));

        if (routed.method == QLatin1String("GET") && !key.isEmpty() && routed.header(QStringLiteral("upgrade")).compare(QStringLiteral("websocket"), Qt::CaseInsensitive) == 0)
        {
            responder.upgradeWebSocket(key, [this](const QString &text) { Trackpad::process(text.toUtf8(), config_); });

            // Un arrastre que se quedó pulsado se suelta al irse el teléfono.
            if (responder.connection() != nullptr)
                connect(responder.connection(), &HttpConnection::closed, this, [] { Trackpad::release(); });

            return;
        }

        if (routed.method == QLatin1String("POST"))
        {
            Trackpad::process(routed.body, config_);
            responder.send(HttpResponse::json(QJsonObject()));

            return;
        }

        responder.send(HttpResponse::error(405, QStringLiteral("method not allowed")));

        return;
    }

    // El logo de una radio del control deck: la imagen de su acción o un monograma.
    if (routed.method == QLatin1String("GET") && routed.path == QLatin1String("/api/controls/radio-logo"))
    {
        radioLogos_.get(config_.get(), routed.queryValue(QStringLiteral("id")), [responder](RadioLogos::Logo logo, bool known) mutable {
            if (!known || logo.bytes.isEmpty())
            {
                responder.send(HttpResponse::json(QJsonObject{{"error", QStringLiteral("Not found")}}, 404));

                return;
            }

            HttpResponse response = HttpResponse::bytes(logo.bytes, logo.mime);

            response.headers.append({QStringLiteral("Cache-Control"), logo.fallback ? QStringLiteral("no-store") : QStringLiteral("public, max-age=3600")});
            response.headers.append({QStringLiteral("X-Content-Type-Options"), QStringLiteral("nosniff")});
            response.headers.append({QStringLiteral("Content-Security-Policy"), QStringLiteral("default-src 'none'; style-src 'unsafe-inline'")});
            responder.send(response);
        });

        return;
    }

    // El marco de fotos: los ids y luego cada foto, reducida. La foto de Immich espera a la red: responde cuando llega.
    if (routed.method == QLatin1String("GET") && routed.path.startsWith(QStringLiteral("/api/photos")))
    {
        if (routed.path == QLatin1String("/api/photos"))
        {
            const PhotoFrame::Listing listing = photos_.list();

            responder.send(HttpResponse::json(QJsonObject{{"ids", QJsonArray::fromStringList(listing.ids)}, {"error", listing.error.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(listing.error)}, {"scanning", listing.scanning}}));

            return;
        }

        const QStringList parts = routed.path.mid(QStringLiteral("/api/photos/").size()).split(QLatin1Char('/'));

        if (parts.size() == 2 && parts[1] == QLatin1String("name"))
        {
            const QString name = photos_.nameOf(parts[0], routed.queryValue(QStringLiteral("widget")));

            responder.send(HttpResponse::json(QJsonObject{{"name", name.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(name)}}));

            return;
        }

        if (parts.size() == 1)
        {
            photos_.picture(parts[0], [responder](PhotoFrame::Picture picture) mutable {
                if (picture.bytes.isEmpty())
                {
                    responder.send(HttpResponse::json(QJsonObject{{"error", picture.error}}, 404));

                    return;
                }

                HttpResponse response = HttpResponse::bytes(picture.bytes, picture.type);

                response.headers.append({QStringLiteral("Cache-Control"), QStringLiteral("private, max-age=86400")});
                responder.send(response);
            });

            return;
        }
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

QJsonValue Agent::mediaAudio() const
{
    // Solo mientras un widget «Reproduciendo» permite la fila de volumen; y como mucho una lectura de `pactl` por segundo.
    bool allowed = false;

    for (const QJsonObject &widget : config_.widgets(QStringLiteral("media")))
        allowed = allowed || widget.value(QStringLiteral("options")).toObject().value(QStringLiteral("volume")).toBool();

    const std::optional<MediaControl::Snapshot> playing = allowed ? media_.current() : std::nullopt;

    if (!playing || playing->app.isEmpty())
        return QJsonValue(QJsonValue::Null);

    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (now - mediaAudioAt_ >= 800 || mediaAudioApp_ != playing->app)
    {
        const std::optional<AppAudio::Level> level = AppAudio::read(playing->app);

        mediaAudio_ = level ? QJsonValue(QJsonObject{{"volume", level->volume}, {"muted", level->muted}, {"canControl", true}}) : QJsonValue(QJsonValue::Null);
        mediaAudioApp_ = playing->app;
        mediaAudioAt_ = now;
    }

    return mediaAudio_;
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

QPair<bool, bool> Agent::privacyWanted() const
{
    bool mic = false;
    bool camera = false;

    // Un widget «En el aire» (o «Estado de la reunión») de una página activa, y una regla sobre el micrófono o la cámara.
    for (const QString &type : {QStringLiteral("onair"), QStringLiteral("meeting-status")})
        for (const QJsonObject &widget : config_.widgets(type))
        {
            const QString source = widget.value(QStringLiteral("options")).toObject().value(QStringLiteral("source")).toString();

            mic = mic || source.isEmpty() || source == QLatin1String("both") || source == QLatin1String("mic");
            camera = camera || source.isEmpty() || source == QLatin1String("both") || source == QLatin1String("camera");
        }

    for (const QJsonValue &value : config_.get().value(QStringLiteral("rules")).toArray())
    {
        const QJsonObject rule = value.toObject();

        if (!rule.value(QStringLiteral("enabled")).toBool(true))
            continue;

        mic = mic || rule.value(QStringLiteral("when")).toString() == QLatin1String("mic-in-use");
        camera = camera || rule.value(QStringLiteral("when")).toString() == QLatin1String("camera-in-use");
    }

    return {mic, camera};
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

    // Las barras de espectro: cada petición mantiene viva la captura unos segundos (los fotogramas también salen por el flujo).
    if (get && path == QLatin1String("/api/spectrum"))
    {
        const bool shown = spectrum_.want();
        QJsonArray bands;

        for (const int band : spectrum_.frame())
            bands.append(band);

        return HttpResponse::json(QJsonObject{{"shown", shown}, {"active", spectrum_.active()}, {"fps", SpectrumAnalyzer::Fps}, {"b", shown && !bands.isEmpty() ? QJsonValue(bands) : QJsonValue(QJsonValue::Null)}});
    }

    // La cámara de un widget: la última imagen en JPEG, o un estado si no hay una fresca.
    if (get && path == QLatin1String("/api/camera"))
    {
        const CameraFeeds::Route route = request.localPort == port_ ? CameraFeeds::Route::Local : (request.localPort == usb_->port() ? CameraFeeds::Route::Usb : CameraFeeds::Route::Wifi);
        const QString fresh = request.queryValue(QStringLiteral("fresh"));
        const CameraFeeds::Answer answer = cameras_.frame(request.header(QStringLiteral("x-phonebox-device")), request.queryValue(QStringLiteral("widget")), fresh == QLatin1String("true") || fresh == QLatin1String("1"), route, request.queryValue(QStringLiteral("screen")) == QLatin1String("1"));

        if (answer.status == 204)
            return HttpResponse::empty(204);

        if (answer.jpeg.isEmpty())
            return HttpResponse::json(QJsonObject{{"state", answer.state}}, answer.status);

        HttpResponse response = HttpResponse::bytes(answer.jpeg, QStringLiteral("image/jpeg"));

        response.headers.append({QStringLiteral("X-Content-Type-Options"), QStringLiteral("nosniff")});

        return response;
    }

    if (get && path == QLatin1String("/api/llamaswap"))
        return HttpResponse::json(llamaSwap_.json());

    if (get && path == QLatin1String("/api/work/conversation"))
        return HttpResponse::json(ClaudeTranscript::forPhone(ClaudeHook::settingsFrom(config_.get()).shareConversation, sessions_.snapshot(), request.queryValue(QStringLiteral("id")), QDir::homePath() + QStringLiteral("/.claude")));

    if (get && path == QLatin1String("/api/work"))
        return HttpResponse::json(sessions_.workJson(WorkBuddyHook::installed(), config_.get()));

    if (get && path == QLatin1String("/api/quotas"))
        return HttpResponse::json(QJsonObject{{"providers", quotas_.snapshot(QDateTime::currentMSecsSinceEpoch())}, {"overview", QJsonValue(QJsonValue::Null)}});

    BridgeApi::Context bridge{clipboardBridge_, config_, notifications_.get()};
    bool bridgeHandled = false;
    const HttpResponse bridgeAnswer = BridgeApi::handle(request, bridge, bridgeHandled);

    if (bridgeHandled)
        return bridgeAnswer;

    AutomationApi::Context automation{charge_, rules_};
    bool automationHandled = false;
    const HttpResponse automationAnswer = AutomationApi::handle(request, automation, automationHandled);

    if (automationHandled)
        return automationAnswer;

    PcApi::Context pc{apps_, audio_, clipboard_, config_, media_, processes_};
    bool pcHandled = false;
    const HttpResponse pcAnswer = PcApi::handle(request, pc, pcHandled);

    if (pcHandled)
        return pcAnswer;

    if (method == QLatin1String("POST") && Lan::underPath(path, QStringLiteral("/api/run")) && path.size() > QStringLiteral("/api/run/").size())
        return runShortcut(request, path.mid(QStringLiteral("/api/run/").size()));

    return HttpResponse::error(404, QStringLiteral("not found"));
}

RuleEngine::Actions Agent::ruleActions()
{
    RuleEngine::Actions actions;

    actions.rules = [this] { return config_.get().value(QStringLiteral("rules")).toArray(); };
    actions.runShortcut = [this](const QString &id) { return Shortcuts::run(config_.get(), id); };
    actions.shortcutState = [this](const QString &id) -> std::optional<bool> {
        const QJsonValue state = Shortcuts::states(config_.get()).value(id);

        return state.isBool() ? std::optional<bool>(state.toBool()) : std::nullopt;
    };

    return actions;
}

RuleEngine::Probes Agent::ruleProbes()
{
    RuleEngine::Probes probes;

    probes.batteries = [] { return BatteryList::read(); };
    probes.cameraApps = [this] { return privacy_.cameraApps(); };
    probes.cpu = [this] { return monitor_.read().value(QStringLiteral("cpu")).toDouble(); };
    probes.cpuTemp = [this] { return monitor_.read().value(QStringLiteral("cpuTemp")).toDouble(-1); };
    probes.frontApp = [this] { return desktop_.frontApp(); };
    probes.idleSeconds = [this] { return desktop_.idleSeconds(); };
    probes.media = [this] { return media_.current(); };
    probes.micApps = [this] { return privacy_.micApps(); };
    probes.phone = [] { return PhoneBattery::last(); };
    probes.processes = [this] { return desktop_.processNames(); };

    return probes;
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
        {"mediaAudio", mediaAudio()},
        {"ping", QJsonValue(QJsonValue::Null)},
        {"rules", QJsonArray::fromStringList(rules_.active())},
        {"rulesPaused", rules_.pausedUntil() == 0 ? QJsonValue(QJsonValue::Null) : QJsonValue(static_cast<double>(rules_.pausedUntil()))},
        {"privacy", privacy_.json()},
        {"obs", QJsonValue(QJsonValue::Null)},
        {"toggles", Shortcuts::states(config)},
        {"cycles", QJsonObject()},
        {"phoneMic", QJsonValue(QJsonValue::Null)},
    };
}
