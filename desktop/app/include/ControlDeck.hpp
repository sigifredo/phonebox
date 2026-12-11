

#ifndef CONTROLDECK_HPP
#define CONTROLDECK_HPP

// own
#include <AppAudio.hpp>

// qt
#include <QJsonObject>
#include <QList>
#include <QString>

/**
 * @brief El estado y los comandos de audio que usan los widgets de control del teléfono (`/api/controls/state` y `/api/controls/command`): el mezclador de
 * aplicaciones, el volumen de una aplicación y el de los dispositivos de salida y entrada (`pactl` en Linux).
 */
class ControlDeck
{
public:
    /// @brief Un dispositivo de audio (una salida o una entrada).
    struct Device
    {
        int channels = 2;
        bool isDefault = false;
        QString id;
        bool muted = false;
        QString name;
        bool output = true;
        int volume = 0;
    };

    ControlDeck() = delete;

    /// @brief Las aplicaciones sonando, una por aplicación (`application:<clave>`), con el volumen más alto y silenciada solo si todas lo están.
    static QJsonArray applications(const QList<AppAudio::Stream> &streams);

    /// @brief Hace un comando: @p kind `session` (una aplicación) o `device`; @p value es el volumen (-1 si no cambia) y @p muted el silencio (-1 si no cambia).
    static QJsonObject command(const QString &kind, const QString &id, int value, int muted);

    /// @brief La clave de la aplicación a la que pertenece un flujo (su programa, o su nombre).
    static QString key(const AppAudio::Stream &stream);

    /// @brief Los niveles de los medidores (siempre vacíos: en Linux no se miden).
    static QJsonObject levels();

    /// @brief Lee la salida de `pactl list sinks` o `pactl list sources`; @p defaultName es el dispositivo por defecto.
    static QList<Device> parseDevices(const QString &text, bool output, const QString &defaultName);

    /// @brief Lo que el teléfono pide en `/api/controls/state`.
    static QJsonObject state();
};

#endif
