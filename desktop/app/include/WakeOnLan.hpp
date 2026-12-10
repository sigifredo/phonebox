

#ifndef WAKEONLAN_HPP
#define WAKEONLAN_HPP

// qt
#include <QByteArray>
#include <QHostAddress>
#include <QList>
#include <QString>
#include <QStringList>

// std
#include <functional>

/**
 * @brief Wake-on-LAN: despierta otro equipo con un paquete mágico, y dice al teléfono las MAC de este para que lo despierte con el agente apagado.
 *
 * El atajo `builtin:wake` lleva `MAC` o `MAC broadcast-IPv4` como argumentos. Solo sale por adaptadores con dirección de red local privada, y la
 * dirección de difusión que se indique debe ser la de una de las redes de este equipo (o 255.255.255.255).
 */
class WakeOnLan
{
public:
    /// @brief Un adaptador desde el que puede salir un paquete: su dirección, la difusión de su subred y su MAC.
    struct Nic
    {
        QString name;
        QHostAddress address;
        QHostAddress broadcast;
        QByteArray mac;
        bool wired = true;
    };

    /// @brief Cómo se envía un paquete: dirección de origen, destino y datos. Lanza el motivo del fallo como texto en @p error.
    using Sender = std::function<bool(const QHostAddress &from, const QHostAddress &to, const QByteArray &packet, QString &error)>;

    WakeOnLan() = delete;

    /// @brief Máximo de MAC que se informan al teléfono.
    static constexpr int MaxReportedMacs = 4;

    /// @brief Puerto UDP de destino.
    static constexpr int Port = 9;

    /// @brief El paquete mágico: 6 bytes 0xFF y la MAC 16 veces.
    static QByteArray buildPacket(const QByteArray &mac);

    /// @brief `AA:BB:CC:DD:EE:FF`.
    static QString formatMac(const QByteArray &mac);

    /// @brief true si un adaptador sirve para enviar: Ethernet o Wi-Fi con dirección privada, máscara con bits de equipo, y que no sea VPN ni contenedor.
    static bool isEligible(const QString &description, bool hasGateway, bool tunnelOrPpp, const QHostAddress &address, const QHostAddress &mask);

    /// @brief true si @p description parece un adaptador de VPN o de contenedor.
    static bool isVpnOrContainerAdapter(const QString &description);

    /// @brief Las MAC de este equipo para el teléfono: primero las de cable, sin repetir, hasta @p MaxReportedMacs.
    static QStringList localMacs(const QList<Nic> &nics);

    static QStringList localMacs();

    /// @brief Los adaptadores desde los que puede salir un paquete, uno por dirección.
    static QList<Nic> nics();

    /// @brief Separa los argumentos del atajo. Devuelve el motivo si no valen, o vacío.
    static QString parseArgs(const QString &args, QByteArray &mac, QHostAddress &broadcast);

    /// @brief Acepta `AA:BB:CC:DD:EE:FF`, `AA-BB-CC-DD-EE-FF` y `AABBCCDDEEFF`; rechaza todo ceros y todo unos.
    static bool parseMac(const QString &text, QByteArray &mac);

    /// @brief Envía el paquete de los argumentos del atajo. Devuelve el motivo del fallo, o vacío si salió al menos un paquete.
    static QString wake(const QString &args);

    static QString wake(const QString &args, const QList<Nic> &nics, const Sender &send);
};

#endif
