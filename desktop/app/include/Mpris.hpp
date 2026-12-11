

#ifndef MPRIS_HPP
#define MPRIS_HPP

// own
#include <MediaControl.hpp>

// qt
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// std
#include <optional>

/**
 * @brief Los reproductores del escritorio de Linux (Spotify, VLC, un navegador con YouTube...) por MPRIS sobre el bus de sesión de D-Bus, con QtDBus y sin
 * programas externos.
 *
 * Cada reproductor es un servicio `org.mpris.MediaPlayer2.<nombre>[.instance<pid>]`. Las llamadas esperan como mucho medio segundo: un reproductor colgado
 * no cuelga el agente. En los demás sistemas no hay reproductores.
 */
class Mpris
{
public:
    /// @brief Un reproductor y lo que dice que suena.
    struct Candidate
    {
        MediaControl::Snapshot media;
        QString service;
    };

    Mpris() = delete;

    /// @brief El reproductor que se muestra: el elegido si sigue ahí, si no el que está sonando (antes un reproductor propio que la integración de Plasma, que
    /// repite al navegador) y si no el primero con una pista.
    static std::optional<Candidate> best(const QList<Candidate> &candidates, const QString &selected);

    /// @brief Hace un método de `org.mpris.MediaPlayer2.Player` sin argumentos (`PlayPause`, `Next`, `Previous`, `Play`, `Pause`, `Stop`). false si no se pudo.
    static bool call(const QString &service, const QString &method);

    /// @brief Lo que dicen las propiedades de `org.mpris.MediaPlayer2.Player` (`PlaybackStatus`, `Metadata`, `Position`, `CanSeek`) de @p service.
    /// Un reproductor parado y sin pista no es «algo suena».
    static std::optional<MediaControl::Snapshot> fromProperties(const QString &service, const QVariantMap &properties);

    /// @brief El nombre con que se distingue una copia de un reproductor (`brave.instance4175`).
    static QString instance(const QString &service);

    /// @brief Lo que suena en @p service, o nada.
    static std::optional<MediaControl::Snapshot> read(const QString &service);

    /// @brief Todo lo que suena en los reproductores abiertos, en orden alfabético de servicio.
    static QList<Candidate> readAll();

    /// @brief Mueve @p service a @p positionMs. false si el reproductor no lo permite.
    static bool seek(const QString &service, qint64 positionMs);

    /// @brief Los servicios MPRIS abiertos, en orden alfabético.
    static QStringList services();

    /// @brief Pone `LoopStatus` (`None`, `Track` o `Playlist`) en @p service. false si no se pudo.
    static bool setLoop(const QString &service, const QString &status);

    /// @brief Pone `Shuffle` en @p service. false si no se pudo.
    static bool setShuffle(const QString &service, bool on);

    /// @brief El nombre corto del reproductor (`brave`), sin el prefijo ni el pid de la copia.
    static QString shortName(const QString &service);
};

#endif
