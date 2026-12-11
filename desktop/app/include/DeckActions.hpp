

#ifndef DECKACTIONS_HPP
#define DECKACTIONS_HPP

// qt
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>

/**
 * @brief Las acciones configuradas del control deck (`controls.actions`): tareas y servidores, sonidos y radios, teclas y texto, atajos, rutas de audio y OSC.
 *
 * El teléfono solo manda el id de la acción: lo que se ejecuta sale siempre de los ajustes. Guarda lo que sigue vivo entre peticiones (las tareas, los
 * reproductores de sonido y radio) y por eso es un objeto del hilo principal.
 */
class DeckActions : public QObject
{
    Q_OBJECT

public:
    /// @brief Hace la acción @p id (`op`: `stop`, `toggle`, `focus`...; @p value para los controles que lo usan) con los ajustes @p config.
    QJsonObject act(const QJsonObject &config, const QString &id, const QString &op, int value);

    /// @brief Las acciones activas como las ve el teléfono (`id`, `label`, `kind`, `state`, `available`).
    QJsonArray describe(const QJsonObject &config);

    /// @brief El único gestor del agente.
    static DeckActions &instance();

    /// @brief El paquete OSC de @p address con un decimal @p value (UDP, `,f`).
    static QByteArray oscPacket(const QString &address, float value);

    /// @brief La línea de órdenes del reproductor @p kind (`ffplay`, `mpv` o `vlc`) para @p target a @p volume (0 a 100).
    static QStringList playerArguments(const QString &kind, const QString &target, int volume);

    /// @brief Lo que contesta un comando: `ok` y, si falló, `error`.
    static QJsonObject result(bool ok, const QString &error = {});

    /// @brief Los atajos como los ve el teléfono (`id`, `label`, `kind`).
    static QJsonArray shortcuts(const QJsonObject &config);

    /// @brief Para a todos los sonidos y radios (@p id vacío) o al de @p id.
    void stopSound(const QString &id);

    /// @brief La salida de la tarea @p id, o un texto que dice que no hay.
    QString taskOutput(const QString &id) const;

private:
    struct Job
    {
        QString output;
        QProcess *process = nullptr;
        QString state = QStringLiteral("Starting");
        bool stopped = false;
    };

    QHash<QString, Job> jobs_;
    QHash<QString, QProcess *> sounds_;

    DeckActions() = default;

    QJsonObject moveAudio(const QJsonObject &action);
    QJsonObject play(const QJsonObject &action, bool stream);
    QString player(bool stream) const;
    QJsonObject sendOsc(const QJsonObject &action, int value);
    QJsonObject startTask(const QJsonObject &config, const QJsonObject &action, bool stop);
};

#endif
