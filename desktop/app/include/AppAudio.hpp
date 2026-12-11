

#ifndef APPAUDIO_HPP
#define APPAUDIO_HPP

// qt
#include <QList>
#include <QString>

// std
#include <optional>

/**
 * @brief El volumen de la app que suena (Spotify, el navegador...) en el mezclador del sistema, no el general del equipo (`pactl` en Linux).
 *
 * La fila de volumen de «Reproduciendo» mueve el volumen del reproductor; si el reproductor no tiene su propio flujo de audio se usa el general.
 */
class AppAudio
{
public:
    /// @brief Un flujo de reproducción del mezclador.
    struct Stream
    {
        QString binary;
        int index = 0;
        bool muted = false;
        QString name;
        int volume = 0;
    };

    /// @brief Volumen (0 a 100) y silencio de la app.
    struct Level
    {
        bool muted = false;
        int volume = 0;
    };

    AppAudio() = delete;

    /// @brief Aplica volumen (@p volume, 0 a 100) y silencio (@p mute, 0 o 1) a @p streams; -1 deja lo que hay. true si cambió alguno.
    static bool apply(const QList<Stream> &streams, int volume, int mute);

    /// @brief Los flujos que son de @p app (el nombre del reproductor de MPRIS, como `spotify` o `firefox`).
    static QList<Stream> matching(const QList<Stream> &streams, const QString &app);

    /// @brief Lee la salida de `pactl list sink-inputs`.
    static QList<Stream> parse(const QString &text);

    /// @brief El volumen de la app, o nada si no tiene flujo propio.
    static std::optional<Level> read(const QString &app);

    /// @brief Cambia el volumen de la app: @p level (0 a 100) o @p op (`up`, `down`, `mute`). Devuelve el resultado, o nada si no tiene flujo propio o falló.
    static std::optional<Level> set(const QString &app, int level, const QString &op);

    /// @brief Los flujos de reproducción del mezclador ahora.
    static QList<Stream> streams();
};

#endif
