

#ifndef PAIRINGAPI_HPP
#define PAIRINGAPI_HPP

// own
#include <HttpRequest.hpp>
#include <HttpResponse.hpp>
#include <PairingCodes.hpp>

// qt
#include <QJsonObject>
#include <QString>
#include <QStringList>

class PairRequests;

/**
 * @brief Las rutas del Wi-Fi: `/api/pair` (por USB), `/api/pair/start|cancel|status|claim|request|poll` y `/api/lan`.
 */
class PairingApi
{
public:
    /// @brief Lo que las rutas necesitan saber del agente.
    struct Context
    {
        QString fingerprint;
        QStringList hosts;
        QJsonObject lan;
        QString pc;
        QString portProblem;
        PairRequests *requests = nullptr;
        int port = 0;
        bool active = false;
        int usbPort = 0;
        QStringList macs;
        QString version;
    };

    PairingApi() = delete;

    /// @brief Atiende @p request; @p handled dice si la ruta es de aquí.
    static HttpResponse handle(const HttpRequest &request, const Context &context, PairingCodes &codes, bool &handled);
};

#endif
