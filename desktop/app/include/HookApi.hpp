

#ifndef HOOKAPI_HPP
#define HOOKAPI_HPP

// own
#include <ApprovalStore.hpp>
#include <ConfigStore.hpp>
#include <CopilotApprovals.hpp>
#include <HttpConnection.hpp>
#include <HttpRequest.hpp>

// std
#include <functional>

/**
 * @brief Las rutas de los agentes de programación con IA: los ganchos de Claude Code (`/api/hooks/claude/...`, que esperan la respuesta del teléfono sin
 * bloquear al resto), su instalación (`/api/claude/hook`) y los permisos que el teléfono contesta (`/api/approvals`).
 */
class HookApi
{
public:
    /// @brief Lo que las rutas usan del agente.
    struct Context
    {
        ApprovalStore &approvals;
        ConfigStore &config;
        CopilotApprovals &copilot;
        std::function<double()> idleSeconds;
        std::function<bool()> phoneConnected;
        int port = 0;
        QString settingsPath;
    };

    HookApi() = delete;

    /// @brief Atiende @p request si es una de estas rutas. Devuelve false si no lo es, y entonces no se tocó @p responder.
    static bool handle(const HttpRequest &request, HttpResponder responder, Context &context);
};

#endif
