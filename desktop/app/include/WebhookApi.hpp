

#ifndef WEBHOOKAPI_HPP
#define WEBHOOKAPI_HPP

// own
#include <HttpRequest.hpp>
#include <HttpResponse.hpp>
#include <PushStore.hpp>

/**
 * @brief La API de webhooks: empujar datos y eventos al panel desde scripts, CI, Home Assistant o cron.
 *
 * - `POST|PUT /api/push/{clave}`: guarda un valor (JSON o texto; `?value=`, `?ttl=` segundos). `GET /api/push` los lista y `DELETE` los quita.
 * - `POST /api/notify`: `{title, text, level, vibrate, sound, page, seconds}` o un texto suelto.
 * - `POST /api/goto/{página}` (`?countdown=`, `?device=`), `/api/goto/next` y `/api/goto/prev`: cambia la página del teléfono.
 * - `POST /api/refresh` (`?reload=1` recarga el panel entero): hace que el teléfono vuelva a leer ajustes y datos.
 */
class WebhookApi
{
public:
    WebhookApi() = delete;

    /// @brief Atiende @p request. @p handled dice si la ruta es de los webhooks; si no, la respuesta no vale.
    static HttpResponse handle(const HttpRequest &request, PushStore &push, bool &handled);
};

#endif
