

#ifndef REQUESTGATE_HPP
#define REQUESTGATE_HPP

// own
#include <ConfigStore.hpp>
#include <HttpRequest.hpp>
#include <UsbLink.hpp>

// qt
#include <QStringList>

/**
 * @brief Quién puede llegar a qué, decidido por el puerto por el que entró la petición.
 *
 * - Puerto local (solo 127.0.0.1): la comprobación de `Host` frena el rebinding de DNS, y de los navegadores solo se acepta la
 *   propia página de ajustes (mismo origen). Las rutas del puente del teléfono se rechazan aquí.
 * - Puerto USB: TLS con el certificado que la app fija, la clave que generó la app y solo las rutas del teléfono.
 * - Puerto Wi-Fi (opcional): solo la API del teléfono, solo por TLS y solo con la clave emparejada.
 */
class RequestGate
{
public:
    /// @brief Resultado de revisar una petición: `status` 0 deja pasar; otro valor es el estado con que se rechaza.
    struct Decision
    {
        int status = 0;
    };

    /// @brief @p lanPort es el puerto Wi-Fi, o 0 si el agente no abrió uno.
    RequestGate(int localPort, const QStringList &sameOrigins, UsbLink &usb, int lanPort, ConfigStore &config);

    Decision check(const HttpRequest &request);

    /// @brief true si la petición entra por el puente del teléfono, que solo se alcanza por USB o Wi-Fi.
    static bool isBridgePath(const QString &path);

    int localPort() const;

    /// @brief true mientras una petición con esta clave en este puerto puede llegar a una ruta del teléfono. Un flujo abierto lo pregunta de nuevo.
    bool phoneAllowed(int port, bool isTls, const QString &method, const QString &path, const QString &origin, const QString &authorization) const;

    /// @brief De dónde vino la petición: `USB`, `Wi-Fi` o `local`.
    QString transport(int port) const;

private:
    ConfigStore &config_;
    int lanPort_;
    int localPort_;
    QStringList sameOrigins_;
    UsbLink &usb_;
};

#endif
