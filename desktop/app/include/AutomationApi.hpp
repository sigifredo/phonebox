

#ifndef AUTOMATIONAPI_HPP
#define AUTOMATIONAPI_HPP

// own
#include <HttpRequest.hpp>
#include <HttpResponse.hpp>

class ChargeGuard;
class RuleEngine;

/**
 * @brief Las rutas de la automatización: la batería del teléfono, la protección de carga y las reglas (pausar y probar).
 */
class AutomationApi
{
public:
    /// @brief Lo que las rutas usan.
    struct Context
    {
        ChargeGuard &charge;
        RuleEngine &rules;
    };

    AutomationApi() = delete;

    /// @brief Atiende @p request si es una de estas rutas; @p handled dice si lo era.
    static HttpResponse handle(const HttpRequest &request, Context &context, bool &handled);
};

#endif
