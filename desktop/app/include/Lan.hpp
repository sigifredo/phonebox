

#ifndef LAN_HPP
#define LAN_HPP

// qt
#include <QJsonObject>
#include <QString>

/**
 * @brief Qué puede pedir el teléfono por Wi-Fi y con qué clave. Las mismas reglas que el agente .NET.
 *
 * Los ajustes, las pruebas y el emparejamiento quedan solo en el puerto local. El `webhookToken` abre únicamente los webhooks.
 */
class Lan
{
public:
    enum class Access
    {
        Denied,
        PairingClaim,
        Phone,
        Webhook
    };

    Lan() = delete;

    /// @brief Las rutas que el teléfono puede usar por Wi-Fi (y por USB).
    static bool allowedOverLan(const QString &path);

    /// @brief Decide el acceso de una petición por el puerto Wi-Fi. @p lan es la sección `lan` de los ajustes.
    static Access authorize(const QJsonObject &lan, const QString &method, const QString &path, const QString &origin, const QString &authorization, const QString &queryToken);

    /// @brief true si @p path es @p prefix o cuelga de él (`/api/state/x` cuelga de `/api/state`). No distingue mayúsculas.
    static bool underPath(const QString &path, const QString &prefix);

    static bool isPairingClaim(const QString &method, const QString &path);

    /// @brief La API de webhooks: otras máquinas de la red pueden empujar datos con su clave.
    static bool isWebhook(const QString &path);

    /// @brief true si @p header es `Bearer <token>` (comparación en tiempo constante).
    static bool matches(const QString &header, const QString &token);

    /// @brief true si @p given es @p token (comparación en tiempo constante).
    static bool matchesQuery(const QString &given, const QString &token);
};

#endif
