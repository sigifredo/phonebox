

#ifndef PIHOOK_HPP
#define PIHOOK_HPP

// own
#include <ClaudeHook.hpp>

// qt
#include <QList>

/**
 * @brief La aprobación en el teléfono de Pi y de Gentle Shell: una extensión de Pi que PhoneBox escribe en la carpeta de extensiones del agente. Una llamada que
 * cambia algo espera al teléfono, y solo un «Denegar» la bloquea: sin teléfono, sin respuesta o con PhoneBox cerrado la llamada sigue, así que la extensión
 * puede detener una herramienta pero nunca ejecutar una.
 */
class PiHook
{
public:
    /// @brief Una carpeta de agente donde se instala la extensión.
    struct Target
    {
        bool exists = false;
        bool installed = false;
        QString label;
        QString path;
    };

    PiHook() = delete;

    static constexpr const char *Endpoint = "/api/hooks/pi/permission";
    static constexpr const char *FileName = "phonebox-approvals.ts";
    static constexpr const char *GentleShellSource = "Gentle Shell";
    static constexpr const char *Marker = "// phonebox:pi-approvals";
    static constexpr const char *PiSource = "Pi";

    /// @brief Instala o quita la extensión en todas las carpetas que existen. Devuelve el error, o vacío.
    static QString configureAll(bool install, int port, int timeoutSec);

    /// @brief El texto de la extensión.
    static QString extensionText(int port, int timeoutSec, const QString &source);

    static QString handle(const QJsonObject &input, const ClaudeHook::Settings &settings, ClaudeHook::Environment &environment, ClaudeHook::Output output);
    static bool installed(const QString &path);
    static QList<Target> targets();
};

#endif
