

#ifndef MEDIACONTROL_HPP
#define MEDIACONTROL_HPP

// own
#include <MediaArt.hpp>

// qt
#include <QByteArray>
#include <QJsonValue>
#include <QString>
#include <QStringList>

// std
#include <optional>

/**
 * @brief Lo que suena en el equipo y sus controles, por MPRIS (QtDBus) en Linux.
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
        QString artUrl;
        QString artist;
        bool canRepeat = false;
        bool canSeek = true;
        bool canShuffle = false;
        qint64 durMs = 0;
        QString player;
        bool playing = false;
        qint64 posMs = 0;
        QString repeat = QStringLiteral("None");
        bool shuffle = false;
        QString title;
    };

    /// @brief La carátula de lo que suena (vacío si no hay).
    QByteArray artBytes() const;

    QString artMime() const;

    /// @brief Hace @p action (`playpause`, `next`, `prev`, `play`, `pause`, `stop` o `seek` con @p ms). false si no se pudo.
    bool control(const QString &action, qint64 ms = -1);

    /// @brief Lo que suena ahora, o nada.
    std::optional<Snapshot> current();

    QJsonValue json();

    /// @brief Pasa al reproductor siguiente (@p step 1) o anterior (@p step -1) de los que hay. false si hay menos de dos.
    bool select(int step);

private:
    MediaArt art_;
    std::optional<Snapshot> cached_;
    qint64 cachedAt_ = 0;
    QStringList players_;
    QString selected_;
    QString shown_;

    QString target();
};

#endif
