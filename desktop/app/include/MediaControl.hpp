

#ifndef MEDIACONTROL_HPP
#define MEDIACONTROL_HPP

// qt
#include <QJsonValue>
#include <QString>

// std
#include <optional>

/**
 * @brief Lo que suena en el equipo y sus controles, con `playerctl` (MPRIS) en Linux.
 *
 * macOS y Windows todavía no tienen implementación: el panel muestra «nada suena».
 */
class MediaControl
{
public:
    /// @brief Lo que muestra el panel: `{app, title, artist, album, playing, posMs, durMs, artId, canSeek, playbackRate}`.
    struct Snapshot
    {
        QString album;
        QString app;
        QString artist;
        bool canSeek = true;
        qint64 durMs = 0;
        bool playing = false;
        qint64 posMs = 0;
        QString title;
    };

    /// @brief Hace @p action (`playpause`, `next`, `prev`, `play`, `pause`, `stop` o `seek` con @p ms). false si no se pudo.
    bool control(const QString &action, qint64 ms = -1);

    /// @brief Lo que suena ahora, o nada.
    std::optional<Snapshot> current();

    QJsonValue json();

    /// @brief Lee una línea de `playerctl metadata --format` con los campos separados por 0x1F.
    static std::optional<Snapshot> parse(const QString &line);

private:
    std::optional<Snapshot> cached_;
    qint64 cachedAt_ = 0;
};

#endif
