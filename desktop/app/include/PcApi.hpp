

#ifndef PCAPI_HPP
#define PCAPI_HPP

// own
#include <HttpRequest.hpp>
#include <HttpResponse.hpp>

class AppCatalog;
class AudioControl;
class ClipboardHistory;
class ConfigStore;
class MediaControl;
class ProcessList;

/**
 * @brief Las rutas que mandan sobre el equipo: volumen, medios, procesos, apps, portapapeles y baterías.
 *
 * Cada ruta que cambia algo solo funciona mientras un widget de una página activa la permite, igual que en el agente .NET.
 */
class PcApi
{
public:
    /// @brief Lo que las rutas usan.
    struct Context
    {
        AppCatalog &apps;
        AudioControl &audio;
        ClipboardHistory &clipboard;
        ConfigStore &config;
        MediaControl &media;
        ProcessList &processes;
    };

    PcApi() = delete;

    /// @brief true si algún widget «Historial del portapapeles» de una página activa tiene «Recordar» encendido.
    static bool clipboardRecording(const ConfigStore &config);

    /// @brief Atiende @p request si es una de estas rutas; @p handled dice si lo era.
    static HttpResponse handle(const HttpRequest &request, Context &context, bool &handled);
};

#endif
