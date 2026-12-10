

#ifndef AUDIOCONTROL_HPP
#define AUDIOCONTROL_HPP

// qt
#include <QJsonValue>
#include <QString>

// std
#include <optional>

/**
 * @brief El volumen general del equipo: lo lee y lo cambia con `wpctl` o `pactl` en Linux y con `osascript` en macOS.
 *
 * En Windows todavía no hay implementación: no lee nada y el panel oculta el control.
 */
class AudioControl
{
public:
    /// @brief Volumen (0 a 100) y silencio.
    struct Level
    {
        bool muted = false;
        int volume = 0;
    };

    /// @brief El volumen actual, o nada si no se puede leer.
    std::optional<Level> current();

    /// @brief `{volume, muted, canControl}` para el panel, o `null`.
    QJsonValue json();

    /// @brief Lee la salida de `pactl get-sink-volume` y `pactl get-sink-mute`.
    static std::optional<Level> parsePactl(const QString &volume, const QString &mute);

    /// @brief Lee la salida de `wpctl get-volume`.
    static std::optional<Level> parseWpctl(const QString &text);

    /// @brief Pone el volumen en @p level (0 a 100) y quita el silencio si no es 0.
    bool setVolume(int level);

    /// @brief Sube o baja @p delta puntos.
    bool step(int delta);

    /// @brief Alterna el silencio.
    bool toggleMute();

private:
    std::optional<Level> cached_;
    qint64 cachedAt_ = 0;

    std::optional<Level> read() const;
};

#endif
