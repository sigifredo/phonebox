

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
 * aplicaciones, el volumen de una aplicación y el de los dispositivos de salida y entrada (`pactl` en Linux) y las acciones configuradas de `DeckActions`.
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

    /// @brief Hace un comando: @p kind `session` (una aplicación), `device` o `media` (con @p op); @p value es el volumen (-1 si no cambia) y @p muted el silencio (-1 si no cambia).
    static QJsonObject command(const QString &kind, const QString &id, const QString &op, int value, int muted, const QJsonObject &config, const QString &lease = {});

    /// @brief El comando `equalizer`: @p op `on`, `off`, `reset` o `band` (@p id es la banda y @p value la ganancia en décimas de dB, INT_MIN si no viene).
    static QJsonObject equalizerCommand(const QString &id, const QString &op, int value, const QJsonObject &config);

    /// @brief La clave de la aplicación a la que pertenece un flujo (su programa, o su nombre).
    static QString key(const AppAudio::Stream &stream);

    /// @brief Los niveles de los medidores (vacíos si `controls.linuxLevels` está apagado o ningún widget los muestra).
    static QJsonObject levels(const QJsonObject &config);

    /// @brief Un comando de medios sobre el reproductor @p id: `playpause`, `next`, `prev`, `seek` (@p value en ms), `shuffle` (0 o 1) o `repeat` (0 ninguna, 1 pista, 2 lista).
    static QJsonObject mediaCommand(const QString &id, const QString &op, int value);

    /// @brief Los reproductores de medios abiertos como los ve el teléfono (`id`, `name`, `title`, `playing`, `position`, `duration`, `canSeek`, `canShuffle`, `canRepeat`, `shuffle`, `repeat`).
    static QJsonArray mediaPlayers();

    /// @brief Lee la salida de `pactl list sinks` o `pactl list sources`; @p defaultName es el dispositivo por defecto.
    static QList<Device> parseDevices(const QString &text, bool output, const QString &defaultName);

    /// @brief Lo que el teléfono pide en `/api/controls/state`.
    static QJsonObject state(const QJsonObject &config);

    /// @brief Los comandos del sistema: `lock`, `monitor-off`, `panic` (silencia todo) y `power-arm`/`power` (suspender, reiniciar, apagar o hibernar con confirmación en dos pasos, solo con `controls.allowPower`).
    static QJsonObject systemCommand(const QString &kind, const QString &id, const QString &lease, const QJsonObject &config);
};

#endif
