

#ifndef CLAUDEHOOK_HPP
#define CLAUDEHOOK_HPP

// own
#include <ApprovalStore.hpp>

// qt
#include <QJsonObject>
#include <QString>

// std
#include <functional>

/**
 * @brief La integración con Claude Code: un gancho `PermissionRequest` en `~/.claude/settings.json` envía cada permiso que Claude Code pide a este agente,
 * que lo muestra en el teléfono y devuelve Permitir o Denegar como la salida del gancho. Sin respuesta no hay salida, y Claude Code pregunta en su
 * terminal como siempre.
 *
 * Otros dos ganchos retiran la tarjeta cuando el usuario contesta en la terminal (`PostToolUse`, `Stop`, `UserPromptSubmit`), y el gancho `Stop` puede
 * convertir el final de un turno en una tarjeta con un campo de texto cuya respuesta es la siguiente instrucción de Claude Code.
 */
class ClaudeHook
{
public:
    /// @brief Lo que el gancho necesita del agente.
    struct Environment
    {
        ApprovalStore &approvals;
        std::function<double()> idleSeconds;
        std::function<bool()> phoneConnected;
    };

    /// @brief Los ajustes `claude`: cuándo se usa el teléfono y cuánto puede tardar.
    struct Settings
    {
        bool onlyWhenAway = false;
        bool phoneApprovals = true;
        bool replyOnStop = false;
        bool shareConversation = false;
        int timeoutSec = 90;
    };

    /// @brief Recibe lo que el gancho imprime, o un objeto vacío si no hay decisión.
    using Output = std::function<void(const QJsonObject &)>;

    ClaudeHook() = delete;

    static constexpr const char *ContinuedEndpoint = "/api/hooks/claude/continued";
    static constexpr const char *Endpoint = "/api/hooks/claude/permission";
    static constexpr const char *ReplyTitle = "Claude finished: reply";
    static constexpr const char *StopEndpoint = "/api/hooks/claude/stop";

    /// @brief La solicitud (en el formato de `PermissionRequest`: `tool_name`, `tool_input`, `cwd`, `session_id`) como tarjeta, o nada si no es un objeto.
    static bool card(const QJsonObject &input, const Settings &settings, ApprovalStore::Approval &out);

    /// @brief Configura los ganchos en @p path (el `settings.json` de Claude Code): los quita y, con @p install, los vuelve a poner. Hace una copia
    /// `.phonebox.bak` antes. Devuelve el error, o vacío.
    static QString configure(bool install, int port, int timeoutSec, const QString &path);

    /// @brief Claude Code siguió sin el teléfono: retira sus tarjetas. Devuelve cuántas.
    static int continued(const QJsonObject &input, ApprovalStore &approvals);

    /// @brief Qué se muestra de lo que la herramienta quiere hacer: el comando, el archivo, la dirección...
    static QString detail(const QString &tool, const QJsonObject &toolInput);

    /// @brief true si @p path tiene nuestros ganchos puestos.
    static bool installed(const QString &path);

    /// @brief true para toda herramienta que no sea de solo lectura conocida (falla cerrando: una herramienta nueva o de un MCP cuenta como escritura).
    static bool isHighRisk(const QString &tool);

    /// @brief Atiende un `PermissionRequest`: pone la tarjeta y entrega a @p output la salida del gancho.
    /// Devuelve el id de la tarjeta puesta, o vacío si no se puso ninguna (y @p output ya se llamó).
    static QString permission(const QJsonObject &input, const Settings &settings, Environment &environment, Output output);

    /// @brief Las preguntas y sus opciones como texto: «Cabecera: Pregunta» y una línea por opción.
    static QString questionDetail(const QJsonObject &toolInput);

    /// @brief Lee los ajustes `claude` del `config.json`.
    static Settings settingsFrom(const QJsonObject &config);

    /// @brief `~/.claude/settings.json`.
    static QString settingsPath();

    /// @brief Atiende el gancho `Stop`: con «responder desde el teléfono» pone una tarjeta con un campo de texto.
    static QString stop(const QJsonObject &input, const Settings &settings, Environment &environment, Output output);

    /// @brief El título de la tarjeta de una herramienta.
    static QString toolTitle(const QString &tool);
};

#endif
