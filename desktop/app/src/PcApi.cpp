

// own
#include <AppAudio.hpp>
#include <AppCatalog.hpp>
#include <AudioControl.hpp>
#include <BatteryList.hpp>
#include <ClipboardHistory.hpp>
#include <ConfigStore.hpp>
#include <ControlDeck.hpp>
#include <DeckActions.hpp>
#include <Dictation.hpp>
#include <KeySender.hpp>
#include <Lan.hpp>
#include <MediaControl.hpp>
#include <PanelWidgets.hpp>
#include <PcApi.hpp>
#include <ProcessList.hpp>

// std
#include <limits>

// qt
#include <QJsonArray>
#include <QJsonObject>
#include <QTimer>

namespace
{
    bool anyWidget(const ConfigStore &config, const QString &type, const QString &option)
    {
        for (const QJsonObject &widget : config.widgets(type))
            if (widget.value(QStringLiteral("options")).toObject().value(option).toBool())
                return true;

        return false;
    }

    /// @brief El widget que se tocó (`páginaId/widgetId`), si es un historial que recuerda.
    QJsonObject tappedClipboard(const ConfigStore &config, const QString &widget)
    {
        for (const QJsonValue &pageValue : config.get().value(QStringLiteral("pages")).toArray())
        {
            const QJsonObject page = pageValue.toObject();

            if (!page.value(QStringLiteral("enabled")).toBool(true))
                continue;

            for (const QJsonValue &widgetValue : page.value(QStringLiteral("widgets")).toArray())
            {
                const QJsonObject item = widgetValue.toObject();

                if (item.value(QStringLiteral("type")).toString() == QLatin1String("clipboard") && page.value(QStringLiteral("id")).toString() + QLatin1Char('/') + item.value(QStringLiteral("id")).toString() == widget && item.value(QStringLiteral("options")).toObject().value(QStringLiteral("record")).toBool())
                    return item;
            }
        }

        return {};
    }

    /// @brief Aplica un cambio de volumen de la petición (`level` u `op`). false si no pidió nada válido o falló.
    bool applyVolume(const HttpRequest &request, AudioControl &audio)
    {
        const QString op = request.queryValue(QStringLiteral("op"));

        if (op == QLatin1String("mute"))
            return audio.toggleMute();

        if (op == QLatin1String("up"))
            return audio.step(5);

        if (op == QLatin1String("down"))
            return audio.step(-5);

        bool ok = false;
        const int level = request.queryValue(QStringLiteral("level")).toInt(&ok);

        return ok && audio.setVolume(level);
    }
} // namespace

bool PcApi::clipboardRecording(const ConfigStore &config) { return anyWidget(config, QStringLiteral("clipboard"), QStringLiteral("record")); }

HttpResponse PcApi::handle(const HttpRequest &request, Context &context, bool &handled)
{
    handled = true;

    const QString &path = request.path;
    const bool get = request.method == QLatin1String("GET") || request.method == QLatin1String("HEAD");
    const bool post = request.method == QLatin1String("POST");

    // Volumen general.
    if (post && path == QLatin1String("/api/volume"))
    {
        if (!applyVolume(request, context.audio))
            return HttpResponse::error(400, QStringLiteral("bad request"));

        return HttpResponse::json(context.audio.json());
    }

    // Medios.
    // Los widgets de control de audio del teléfono (mezclador de aplicaciones, volumen de una aplicación y de los dispositivos).
    if (get && path == QLatin1String("/api/controls/state"))
        return HttpResponse::json(ControlDeck::state(context.config.get()));

    if (get && path.startsWith(QStringLiteral("/api/controls/task-output/")))
        return HttpResponse::text(DeckActions::instance().taskOutput(path.mid(QStringLiteral("/api/controls/task-output/").size())));

    if (get && path == QLatin1String("/api/controls/levels"))
        return HttpResponse::json(ControlDeck::levels(context.config.get()));

    if (post && path.startsWith(QStringLiteral("/api/controls/command/")))
    {
        bool hasValue = false;
        const int value = request.queryValue(QStringLiteral("value")).toInt(&hasValue);
        const QString kind = path.mid(QStringLiteral("/api/controls/command/").size());
        const QString muted = request.queryValue(QStringLiteral("muted"));

        return HttpResponse::json(ControlDeck::command(kind, request.queryValue(QStringLiteral("id")), request.queryValue(QStringLiteral("op")), hasValue ? value : (kind == QLatin1String("equalizer") ? std::numeric_limits<int>::min() : -1), muted == QLatin1String("true") ? 1 : (muted == QLatin1String("false") ? 0 : -1), context.config.get(), request.queryValue(QStringLiteral("lease"))));
    }

    // Dictado: el texto que reconoció el teléfono (va en la URL, con la tecla en su lugar si es la fila de teclas).
    if (post && path == QLatin1String("/api/dictate"))
    {
        const QString widget = request.queryValue(QStringLiteral("widget"));
        const QString key = request.queryValue(QStringLiteral("key"));
        const Dictation::Result result = key.isEmpty() ? Dictation::type(context.config, widget, request.queryValue(QStringLiteral("text"))) : Dictation::press(context.config, widget, key, request.queryValue(QStringLiteral("mods")));

        return result.error.isEmpty() ? HttpResponse::json(QJsonObject{{"ok", true}}) : HttpResponse::json(QJsonObject{{"error", result.error}}, result.status);
    }

    // La consola de apps solo existe en Windows: en los demás sistemas el widget lo dice y no manda teclas.
    if (get && path == QLatin1String("/api/console"))
    {
        bool found = false;
        const QJsonObject options = PanelWidgets::find(context.config, request.queryValue(QStringLiteral("widget")), QStringLiteral("app-console"), &found);

        if (!found)
            return HttpResponse::json(QJsonObject{{"error", QStringLiteral("this app console widget isn't on an enabled page of this phone")}}, 404);

        return HttpResponse::json(QJsonObject{{"supported", false}, {"control", options.value(QStringLiteral("control")).toBool()}, {"profile", QJsonValue(QJsonValue::Null)}});
    }

    if (post && path.startsWith(QStringLiteral("/api/console/")))
        return HttpResponse::json(QJsonObject{{"error", QStringLiteral("the app console needs Windows")}}, 409);

    if (get && path == QLatin1String("/api/media"))
        return HttpResponse::json(QJsonObject{{"media", context.media.json()}});

    if (post && path == QLatin1String("/api/media/volume"))
    {
        // La fila de volumen solo funciona mientras un widget «Reproduciendo» de una página activa la permite.
        if (!anyWidget(context.config, QStringLiteral("media"), QStringLiteral("volume")))
            return HttpResponse::error(404, QStringLiteral("not found"));

        // El volumen de la app que suena, no el del equipo; sin flujo propio, el general.
        const std::optional<MediaControl::Snapshot> playing = context.media.current();
        const QString op = request.queryValue(QStringLiteral("op"));
        bool hasLevel = false;
        const int level = request.queryValue(QStringLiteral("level")).toInt(&hasLevel);

        if (playing && !playing->app.isEmpty() && AppAudio::read(playing->app))
        {
            const std::optional<AppAudio::Level> applied = AppAudio::set(playing->app, hasLevel ? level : -1, op);

            if (!applied)
                return HttpResponse::json(QJsonObject{{"error", QStringLiteral("The playing app's volume could not be changed.")}}, 500);

            return HttpResponse::json(QJsonObject{{"volume", applied->volume}, {"muted", applied->muted}, {"canControl", true}, {"perApp", true}});
        }

        if (!applyVolume(request, context.audio))
            return HttpResponse::error(400, QStringLiteral("bad request"));

        QJsonObject out = context.audio.json().toObject();

        out[QStringLiteral("perApp")] = false;

        return HttpResponse::json(out);
    }

    // «Reproduciendo» pasa de un reproductor a otro.
    if (post && path == QLatin1String("/api/media/select"))
    {
        if (!anyWidget(context.config, QStringLiteral("media"), QStringLiteral("volume")))
            return HttpResponse::error(404, QStringLiteral("not found"));

        bool ok = false;
        const int step = request.queryValue(QStringLiteral("step")).toInt(&ok);

        if (!context.media.select(ok ? step : 1))
            return HttpResponse::error(400, QStringLiteral("bad request"));

        return HttpResponse::json(QJsonObject{{"ok", true}, {"media", context.media.json()}});
    }

    if (get && path == QLatin1String("/api/art"))
    {
        const QByteArray art = context.media.artBytes();

        if (art.isEmpty())
            return HttpResponse::error(404, QStringLiteral("not found"));

        return HttpResponse::bytes(art, context.media.artMime());
    }

    if (post && Lan::underPath(path, QStringLiteral("/api/media")) && path.size() > QStringLiteral("/api/media/").size())
    {
        bool ok = false;
        const qint64 ms = request.queryValue(QStringLiteral("ms")).toLongLong(&ok);

        if (!context.media.control(path.mid(QStringLiteral("/api/media/").size()), ok ? ms : -1))
            return HttpResponse::error(400, QStringLiteral("bad request"));

        return HttpResponse::json(QJsonObject{{"ok", true}, {"media", context.media.json()}});
    }

    // Procesos.
    if (get && path == QLatin1String("/api/procs"))
    {
        bool ok = false;
        const int top = request.queryValue(QStringLiteral("top")).toInt(&ok);

        return HttpResponse::json(context.processes.list(qBound(1, ok ? top : 40, 200)));
    }

    // Tiempo de uso: el agente de referencia solo lo registra en Windows; en el resto el widget lo dice (si el widget está en una página activa).
    if (get && path == QLatin1String("/api/computer-time"))
    {
        if (context.config.widgets(QStringLiteral("computer-time")).isEmpty())
            return HttpResponse::json(QJsonObject{{"error", QStringLiteral("this Computer time widget isn't on an enabled page of this phone")}}, 404);

        return HttpResponse::json(QJsonObject{{"supported", false}, {"enabled", false}});
    }

    if (get && path == QLatin1String("/api/computer-time/apps"))
        return HttpResponse::json(QJsonObject{{"apps", QJsonArray()}});

    if (post && path == QLatin1String("/api/computer-time/clear"))
        return HttpResponse::json(QJsonObject{{"ok", true}});

    if (get && path == QLatin1String("/api/procs/detail"))
        return HttpResponse::json(context.processes.detail(request.queryValue(QStringLiteral("name"))));

    if (get && path == QLatin1String("/api/procs/icon"))
    {
        const QByteArray png = context.apps.iconForProcess(request.queryValue(QStringLiteral("name")));

        return png.isEmpty() ? HttpResponse::error(404, QStringLiteral("not found")) : HttpResponse::bytes(png, QStringLiteral("image/png"));
    }

    if (post && path == QLatin1String("/api/procs/kill"))
    {
        if (!context.config.allowKill())
            return HttpResponse::json(QJsonObject{{"killed", 0}, {"failed", 0}, {"error", QStringLiteral("Terminating processes is disabled in the settings")}}, 403);

        bool hasPid = false;
        const int pid = request.queryValue(QStringLiteral("pid")).toInt(&hasPid);
        const ProcessList::KillResult result = hasPid ? context.processes.killPid(pid) : context.processes.killName(request.queryValue(QStringLiteral("name")));

        return HttpResponse::json(QJsonObject{{"killed", result.killed}, {"failed", result.failed}, {"error", result.error.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(result.error)}}, result.killed > 0 ? 200 : 409);
    }

    // Todas las apps.
    if (get && path == QLatin1String("/api/apps"))
    {
        QJsonArray apps;

        if (AppCatalog::supported())
            for (const AppCatalog::App &app : context.apps.list())
                apps.append(QJsonObject{{"id", app.id}, {"name", app.name}});

        return HttpResponse::json(QJsonObject{{"supported", AppCatalog::supported()}, {"canOpen", AppCatalog::supported() && !context.config.widgets(QStringLiteral("apps")).isEmpty()}, {"apps", apps}});
    }

    if (get && path == QLatin1String("/api/apps/icon"))
    {
        const QByteArray png = context.apps.iconPng(request.queryValue(QStringLiteral("id")));

        if (png.isEmpty())
            return HttpResponse::error(404, QStringLiteral("not found"));

        return HttpResponse::bytes(png, QStringLiteral("image/png"));
    }

    if (post && path == QLatin1String("/api/apps/open"))
    {
        if (context.config.widgets(QStringLiteral("apps")).isEmpty())
            return HttpResponse::json(QJsonObject{{"error", QStringLiteral("Add an All apps widget to a page to open apps from the phone")}}, 400);

        const QString error = context.apps.open(request.queryValue(QStringLiteral("id")));

        return error.isEmpty() ? HttpResponse::json(QJsonObject{{"ok", true}}) : HttpResponse::json(QJsonObject{{"error", error}}, 400);
    }

    // Baterías de los dispositivos.
    if (get && path == QLatin1String("/api/batteries"))
        return HttpResponse::json(QJsonObject{{"devices", BatteryList::read()}});

    // Historial del portapapeles.
    if (get && path == QLatin1String("/api/clipboard"))
    {
        const bool recording = clipboardRecording(context.config);

        return HttpResponse::json(QJsonObject{{"recording", recording}, {"windows", true}, {"items", recording ? context.clipboard.snapshot() : QJsonArray()}});
    }

    if (post && path == QLatin1String("/api/clipboard/clear"))
    {
        if (!clipboardRecording(context.config))
            return HttpResponse::json(QJsonObject{{"error", QStringLiteral("This phone shows no Clipboard history widget")}}, 403);

        context.clipboard.clear();

        return HttpResponse::json(QJsonObject{{"ok", true}});
    }

    if (post && Lan::underPath(path, QStringLiteral("/api/clipboard")) && path.size() > QStringLiteral("/api/clipboard/").size())
    {
        bool ok = false;
        const int id = path.mid(QStringLiteral("/api/clipboard/").size()).toInt(&ok);
        const QJsonObject tapped = ok ? tappedClipboard(context.config, request.queryValue(QStringLiteral("widget"))) : QJsonObject();

        if (!ok)
            return HttpResponse::error(404, QStringLiteral("not found"));

        if (tapped.isEmpty())
            return HttpResponse::json(QJsonObject{{"error", QStringLiteral("This widget doesn't remember copies")}}, 403);

        switch (context.clipboard.use(id))
        {
            case ClipboardHistory::Use::Gone:
                return HttpResponse::json(QJsonObject{{"error", QStringLiteral("That copy is gone")}}, 404);

            case ClipboardHistory::Use::Busy:
                return HttpResponse::json(QJsonObject{{"error", QStringLiteral("The clipboard is busy, try again")}}, 503);

            case ClipboardHistory::Use::Done:
                break;
        }

        // Pegar con Ctrl+V solo si la opción «pegar» del widget tocado está encendida.
        if (tapped.value(QStringLiteral("options")).toObject().value(QStringLiteral("paste")).toBool())
            QTimer::singleShot(80, [] { KeySender::sendKeys(QStringLiteral("ctrl+v")); });

        return HttpResponse::json(QJsonObject{{"ok", true}});
    }

    handled = false;

    return {};
}
