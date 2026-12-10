

#ifndef USBLINK_HPP
#define USBLINK_HPP

// qt
#include <QHash>
#include <QMutex>
#include <QSet>
#include <QString>
#include <QStringList>

/**
 * @brief La conexión USB del teléfono.
 *
 * `adb reverse` hace que 127.0.0.1:8765 del teléfono llegue a la PC, pero esa dirección está abierta a todas las apps del
 * teléfono. Por eso el túnel termina en un puerto propio, con TLS (la app fija el certificado) y toda petición lleva la clave que
 * generó la app PhoneBox. El agente la lee por adb de un proveedor de contenido que solo el shell de adb puede leer.
 */
class UsbLink
{
public:
    enum class Access
    {
        Allowed,
        Forbidden,
        Unauthorized
    };

    /// @brief El paquete de la app y su proveedor de contenido con la clave y con el lugar donde el agente deja la huella del certificado.
    static const QString KeyUri;
    static const QString Package;
    static const QString PinUri;

    /// @brief @p port es el puerto de la PC donde termina el túnel; @p pin, el SHA-256 en hexadecimal del certificado.
    UsbLink(int port, const QString &pin);

    /// @brief Qué puede usar el teléfono por USB: las rutas de Wi-Fi, sus datos de emparejamiento y el proxy de feeds.
    static bool allowed(const QString &method, const QString &path);

    /// @brief Un puerto libre de la interfaz local.
    static int freeLoopbackPort();

    /// @brief true si `dumpsys package` lista el proveedor de claves como el de la app (otra app pudo quitarle el nombre).
    static bool ownsKeyProvider(const QString &dumpsys);

    /// @brief La clave de la salida de `content query` (`Row: 0 key=...`), o vacío.
    static QString parseKey(const QString &output);

    /// @brief El `versionName` de la salida de `dumpsys package`, o vacío.
    static QString parseVersionName(const QString &output);

    Access authorize(const QString &method, const QString &path, const QString &origin, const QString &authorization);

    /// @brief Olvida la clave de una serie.
    void forget(const QString &serial);

    bool hasKey(const QString &serial) const;

    QString pin() const;

    int port() const;

    /// @brief Olvida las claves de los teléfonos que ya no están conectados.
    void retain(const QSet<QString> &serials);

    void setKey(const QString &serial, const QString &key);

    /// @brief true una vez después de que llegó una petición con una clave desconocida (app reinstalada, teléfono nuevo).
    bool takeUnknownKey();

private:
    mutable QMutex lock_;
    QHash<QString, QString> keys_;
    QString pin_;
    int port_;
    bool unknownKey_ = false;
};

#endif
