

#ifndef CLAUDEHOOK_HPP
#define CLAUDEHOOK_HPP

// own
#include <ApprovalStore.hpp>

// qt
#include <QJsonObject>
#include <QList>
#include <QString>

// std
#include <functional>
#include <optional>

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
        bool answerQuestions = false;
        bool cursorApprovals = false;
        bool gentleShellApprovals = false;
        bool onlyWhenAway = false;
        bool phoneApprovals = true;
        bool piApprovals = false;
        bool replyOnStop = false;
        bool shareConversation = false;
        int timeoutSec = 90;
        bool typedAnswers = false;
        bool workBuddyApprovals = false;
    };

    /// @brief Recibe la decisión de una tarjeta de permiso: `allow`, `always`, `deny` o vacío si no hubo ninguna.
    using Decision = std::function<void(const QString &)>;

    /// @brief Una pregunta de `AskUserQuestion` que el teléfono puede contestar: el texto y sus opciones.
    struct Question
    {
        QList<ApprovalStore::Option> options;
        QString text;
    };

    /// @brief Recibe lo que el gancho imprime, o un objeto vacío si no hay decisión.
    using Output = std::function<void(const QJsonObject &)>;

    ClaudeHook() = delete;

    static constexpr const char *ContinuedEndpoint = "/api/hooks/claude/continued";
    static constexpr const char *Endpoint = "/api/hooks/claude/permission";
    static constexpr const char *ReplyTitle = "Claude finished: reply";
    static constexpr const char *StopEndpoint = "/api/hooks/claude/stop";

    /// @brief La pregunta si @p toolInput es una sola pregunta de opción única de la forma conocida (si no, la tarjeta es de texto y se contesta en el equipo).
    static std::optional<Question> answerableQuestion(const QJsonObject &toolInput);

    /// @brief La solicitud (en el formato de `PermissionRequest`: `tool_name`, `tool_input`, `cwd`, `session_id`) como tarjeta, o nada si no es un objeto.
    static bool card(const QJsonObject &input, const Settings &settings, ApprovalStore::Approval &out, const QString &source = QStringLiteral("Claude Code"), int timeoutSec = -1);

    /// @brief Configura los ganchos en @p path (el `settings.json` de Claude Code): los quita y, con @p install, los vuelve a poner. Hace una copia
    /// `.phonebox.bak` antes. Devuelve el error, o vacío.
    static QString configure(bool install, int port, int timeoutSec, const QString &path, const QString &endpoint = QLatin1String(Endpoint));

    /// @brief Claude Code siguió sin el teléfono: retira sus tarjetas. Devuelve cuántas.
    static int continued(const QJsonObject &input, ApprovalStore &approvals);

    /// @brief Pone la tarjeta de permiso de @p source y llama a @p done con la decisión. Devuelve el id de la tarjeta, o vacío si no se puso ninguna (y @p done
    /// ya se llamó con vacío). No mira los interruptores del agente: eso es de cada gancho.
    static QString decide(const QJsonObject &input, const Settings &settings, Environment &environment, const QString &source, int timeoutSec, Decision done);

    /// @brief La salida de un gancho `PermissionRequest` para una decisión (vacía si no hubo ninguna).
    static QJsonObject decisionOutput(const QString &decision);

    /// @brief Qué se muestra de lo que la herramienta quiere hacer: el comando, el archivo, la dirección...
    static QString detail(const QString &tool, const QJsonObject &toolInput);

    /// @brief true si @p path tiene nuestros ganchos puestos.
    static bool installed(const QString &path, const QString &endpoint = QLatin1String(Endpoint));

    /// @brief true para toda herramienta que no sea de solo lectura conocida (falla cerrando: una herramienta nueva o de un MCP cuenta como escritura).
    static bool isHighRisk(const QString &tool);

    /// @brief true si @p hook (una entrada de un `hooks` de Claude Code) es el nuestro para @p endpoint.
    static bool isOurs(const QJsonValue &hook, const QString &endpoint);

    /// @brief Atiende un `PermissionRequest`: pone la tarjeta y entrega a @p output la salida del gancho.
    /// Devuelve el id de la tarjeta puesta, o vacío si no se puso ninguna (y @p output ya se llamó).
    static QString permission(const QJsonObject &input, const Settings &settings, Environment &environment, Output output);

    /// @brief Atiende un `PermissionRequest` de otro agente (Codex, WorkBuddy...) que habla el protocolo de Claude Code: mira @p enabled y «solo si estoy lejos»
    /// y pone la tarjeta de @p source.
    static QString permissionFor(const QString &source, bool enabled, const QJsonObject &input, const Settings &settings, Environment &environment, Output output);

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
