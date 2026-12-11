

#ifndef WORKBUDDYHOOK_HPP
#define WORKBUDDYHOOK_HPP

// own
#include <ClaudeHook.hpp>
#include <ConfigStore.hpp>

/**
 * @brief El gancho de permisos de WorkBuddy: el mismo contrato `PermissionRequest` de Claude Code, desde `~/.workbuddy/settings.json`, con su propio interruptor.
 */
class WorkBuddyHook
{
public:
    WorkBuddyHook() = delete;

    static constexpr const char *ElicitationEndpoint = "/api/hooks/workbuddy/elicitation";
    static constexpr const char *Endpoint = "/api/hooks/workbuddy/permission";

    /// @brief true si @p config deja contestar los permisos de WorkBuddy en el teléfono: el interruptor y un widget de sesiones activo con `workBuddyApprovals`.
    static bool allowed(const ConfigStore &config);

    /// @brief Pone o quita el gancho. Devuelve el error, o vacío.
    static QString configure(bool install, int port, int timeoutSec);

    static QString handle(const QJsonObject &input, const ClaudeHook::Settings &settings, const ConfigStore &config, ClaudeHook::Environment &environment, ClaudeHook::Output output);
    static bool installed();
    static QString settingsPath();
};

#endif
