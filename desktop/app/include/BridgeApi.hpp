

#ifndef BRIDGEAPI_HPP
#define BRIDGEAPI_HPP

// own
#include <HttpRequest.hpp>
#include <HttpResponse.hpp>

class ClipboardBridge;
class ConfigStore;
class NotificationBridge;

/**
 * @brief Las rutas del puente con el teléfono: `POST /api/bridge/clipboard`, `POST /api/bridge/notification` y su prueba.
 *
 * Todo el texto que llega del teléfono es dato inerte: se pone en el portapapeles o se muestra, nunca se ejecuta ni se interpreta. Cada ruta
 * rechaza lo más barato primero (quién pregunta, el interruptor) y solo después lee el cuerpo.
 */
class BridgeApi
{
public:
    /// @brief Lo que las rutas usan; @p notifications puede ser nulo si este sistema no sabe mostrar notificaciones.
    struct Context
    {
        ClipboardBridge &clipboard;
        ConfigStore &config;
        NotificationBridge *notifications;
    };

    BridgeApi() = delete;

    /// @brief Lo más grande que lee la ruta del portapapeles (el límite del texto es menor: el JSON escapa y crece).
    static constexpr int MaxClipboardBytes = 512 * 1024;

    /// @brief Lo más grande que lee la ruta de notificaciones.
    static constexpr int MaxNotificationBytes = 64 * 1024;

    /// @brief El id de teléfono de la cabecera, solo si parece uno (letras y dígitos, hasta 32); si no, vacío.
    static QString deviceId(const QString &header);

    /// @brief Atiende @p request si es una de estas rutas; @p handled dice si lo era.
    static HttpResponse handle(const HttpRequest &request, Context &context, bool &handled);
};

#endif
