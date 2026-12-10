

#ifndef LAN_HPP
#define LAN_HPP

// qt
#include <QJsonObject>
#include <QString>
#include <QStringList>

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

    /// @brief Las direcciones IPv4 de este equipo por las que el teléfono lo alcanza: la red local primero y Tailscale después.
    static QStringList addresses();

    /// @brief Las rutas que el teléfono puede usar por Wi-Fi (y por USB).
    static bool allowedOverLan(const QString &path);

    /// @brief Decide el acceso de una petición por el puerto Wi-Fi. @p lan es la sección `lan` de los ajustes.
    static Access authorize(const QJsonObject &lan, const QString &method, const QString &path, const QString &origin, const QString &authorization, const QString &queryToken);

    /// @brief true si la interfaz @p name tiene una puerta de enlace IPv4 por defecto. Solo se sabe en Linux; en otros sistemas, false.
    static bool hasDefaultGateway(const QString &name);

    static bool isPairingClaim(const QString &method, const QString &path);

    /// @brief La API de webhooks: otras máquinas de la red pueden empujar datos con su clave.
    static bool isWebhook(const QString &path);

    /// @brief true si @p header es `Bearer <token>` (comparación en tiempo constante).
    static bool matches(const QString &header, const QString &token);

    /// @brief true si @p given es @p token (comparación en tiempo constante).
    static bool matchesQuery(const QString &given, const QString &token);

    /// @brief Los adaptadores virtuales (Hyper-V, WSL, VMware, Bluetooth) se saltan, salvo que tengan puerta de enlace IPv4.
    static bool shouldSkipAdapter(const QString &description, bool hasIpv4Gateway);

    /// @brief true si @p path es @p prefix o cuelga de él (`/api/state/x` cuelga de `/api/state`). No distingue mayúsculas.
    static bool underPath(const QString &path, const QString &prefix);
};

#endif
