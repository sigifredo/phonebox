

#ifndef CODEXHOOK_HPP
#define CODEXHOOK_HPP

// own
#include <ClaudeHook.hpp>

/**
 * @brief El gancho de permisos de Codex: usa el mismo contrato `PermissionRequest` que Claude Code, desde `~/.codex/hooks.json` (o `$CODEX_HOME`).
 */
class CodexHook
{
public:
    CodexHook() = delete;

    static constexpr const char *Endpoint = "/api/hooks/codex/permission";

    /// @brief Pone o quita el gancho. Devuelve el error, o vacío.
    static QString configure(bool install, int port, int timeoutSec);

    /// @brief Atiende un permiso de Codex con los interruptores de Claude Code.
    static QString handle(const QJsonObject &input, const ClaudeHook::Settings &settings, ClaudeHook::Environment &environment, ClaudeHook::Output output);

    /// @brief `hooks.json` de Codex.
    static QString hooksPath();

    static bool installed();
};

#endif
