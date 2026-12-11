

// own
#include <BridgeApi.hpp>
#include <ClipboardBridge.hpp>
#include <ConfigStore.hpp>
#include <NotificationBridge.hpp>

// qt
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>

namespace
{
    HttpResponse refuse(int status, const QString &message) { return HttpResponse::json(QJsonObject{{"error", message}}, status); }

    bool bridgeSwitch(const ConfigStore &config, const QString &name) { return config.get().value(QStringLiteral("bridge")).toObject().value(name).toBool(); }

    /// @brief Lee el cuerpo como un objeto JSON. @p error dice por qué no (413 o 400), o queda vacío.
    QJsonObject readObject(const HttpRequest &request, int max, int &status, QString &error)
    {
        if (request.body.size() > max)
        {
            status = 413;
            error = QStringLiteral("request too large");

            return {};
        }

        QJsonParseError parse;
        const QJsonDocument document = QJsonDocument::fromJson(request.body, &parse);

        if (parse.error != QJsonParseError::NoError || !document.isObject())
        {
            status = 400;
            error = QStringLiteral("invalid JSON");

            return {};
        }

        return document.object();
    }

    HttpResponse receiveNotification(NotificationBridge &bridge, const NotificationBridge::Phone &phone, const QString &device)
    {
        switch (bridge.receive(phone, device))
        {
            case NotificationBridge::Result::Off:
                return refuse(403, QStringLiteral("off"));

            case NotificationBridge::Result::Queued:
            case NotificationBridge::Result::Duplicate:
                break;
        }

        return HttpResponse::json(QJsonObject{{"ok", true}});
    }
} // namespace

QString BridgeApi::deviceId(const QString &header)
{
    if (header.trimmed().isEmpty() || header.size() > 32)
        return {};

    for (const QChar &ch : header)
        if (!(ch.isLetterOrNumber() && ch.unicode() < 128))
            return {};

    return header;
}

HttpResponse BridgeApi::handle(const HttpRequest &request, Context &context, bool &handled)
{
    handled = true;

    const QString device = deviceId(request.header(QStringLiteral("x-phonebox-device")));

    if (request.method == QLatin1String("POST") && request.path == QLatin1String("/api/bridge/clipboard"))
    {
        if (!bridgeSwitch(context.config, QStringLiteral("clipboard")))
            return refuse(403, QStringLiteral("off"));

        int status = 400;
        QString error;
        const QJsonObject body = readObject(request, MaxClipboardBytes, status, error);

        if (!error.isEmpty())
            return refuse(status, error);

        const QJsonValue text = body.value(QStringLiteral("text"));

        if (!text.isString() || text.toString().isEmpty())
            return refuse(400, QStringLiteral("give a text"));

        switch (context.clipboard.receiveFromPhone(text.toString(), device))
        {
            case ClipboardBridge::Result::Off:
                return refuse(403, QStringLiteral("off"));

            case ClipboardBridge::Result::TooLarge:
                return refuse(413, QStringLiteral("too large"));

            case ClipboardBridge::Result::Failed:
                return refuse(500, QStringLiteral("could not write the clipboard"));

            case ClipboardBridge::Result::Stored:
                break;
        }

        return HttpResponse::json(QJsonObject{{"ok", true}});
    }

    if (request.method == QLatin1String("POST") && request.path == QLatin1String("/api/bridge/notification"))
    {
        // Sin soporte o con el interruptor apagado se rechaza antes de leer el cuerpo.
        if (!context.notifications)
            return refuse(501, QStringLiteral("not supported on this system"));

        if (!context.notifications->enabled())
            return refuse(403, QStringLiteral("off"));

        int status = 400;
        QString error;
        const QJsonObject body = readObject(request, MaxNotificationBytes, status, error);

        if (!error.isEmpty())
            return refuse(status, error);

        const auto str = [&body](const char *name) { return body.value(QLatin1String(name)).isString() ? body.value(QLatin1String(name)).toString() : QString(); };
        NotificationBridge::Phone phone;

        phone.key = str("key").left(128);
        phone.title = str("title");
        phone.text = str("text");

        if (phone.key.isEmpty() || (phone.title.isEmpty() && phone.text.isEmpty()))
            return refuse(400, QStringLiteral("give a key and a title or a text"));

        phone.app = str("app");
        phone.package = str("package");
        phone.category = !str("category").isEmpty() && str("category").size() <= 32 ? str("category") : QStringLiteral("message");
        phone.time = static_cast<qint64>(body.value(QStringLiteral("time")).toDouble());

        return receiveNotification(*context.notifications, phone, device);
    }

    // El botón de prueba de los ajustes: solo desde este equipo (no está en la lista del Wi-Fi).
    if (request.method == QLatin1String("POST") && request.path == QLatin1String("/api/bridge/notification/test"))
    {
        if (!context.notifications)
            return refuse(501, QStringLiteral("not supported on this system"));

        if (!context.notifications->enabled())
            return refuse(403, QStringLiteral("Show phone notifications is off: turn it on and save first"));

        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        NotificationBridge::Phone phone;

        phone.app = QStringLiteral("PhoneBox");
        phone.category = QStringLiteral("message");
        phone.key = QStringLiteral("test-%1").arg(now);
        phone.package = QStringLiteral("net.oxog.phonebox");
        phone.text = QStringLiteral("If you can read this, the phone bridge works on this computer.");
        phone.title = QStringLiteral("PhoneBox test");

        return receiveNotification(*context.notifications, phone, QStringLiteral("test"));
    }

    handled = false;

    return {};
}
