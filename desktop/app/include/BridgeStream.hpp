

#ifndef BRIDGESTREAM_HPP
#define BRIDGESTREAM_HPP

// qt
#include <QList>
#include <QMutex>
#include <QObject>
#include <QString>

// std
#include <functional>
#include <optional>

/**
 * @brief Los últimos eventos del puente (portapapeles), solo en memoria, que leen los flujos `/api/bridge/stream` de los teléfonos.
 *
 * Está separado del `PushStore` del panel porque el texto del puente nunca debe guardarse en `data.json`.
 */
class BridgeStream : public QObject
{
    Q_OBJECT

public:
    /// @brief Un evento. @p origin es el id del teléfono que lo mandó, o vacío si salió de este equipo.
    struct Event
    {
        qint64 atMs = 0;
        QString name;
        QString origin;
        qint64 seq = 0;
        QString text;
    };

    /// @brief Qué le toca a un flujo nuevo: desde dónde sigue y qué se le manda primero.
    struct Resumed
    {
        QList<Event> replay;
        qint64 start = 0;
    };

    /// @brief @p clock da la hora en milisegundos (las pruebas la mueven).
    explicit BridgeStream(std::function<qint64()> clock = {}, QObject *parent = nullptr);

    static constexpr int MaxEvents = 20;

    /// @brief Cuánto puede tener un evento para repetirse a un teléfono que se reconecta con `Last-Event-ID`.
    static constexpr qint64 ReplayWindowMs = 2 * 60 * 1000;

    /// @brief Olvida todo lo guardado (se apagó el puente). La numeración sigue.
    void clear();

    /// @brief El cuadro SSE de un evento.
    static QByteArray frame(const Event &event);

    /// @brief El número que se manda en `Last-Event-ID` (solo dígitos, hasta 19), o nada.
    static std::optional<qint64> lastEventId(const QStringList &headers);

    /// @brief Quita lo caducado.
    void prune();

    /// @brief Añade un evento y avisa a los flujos.
    Event publish(const QString &name, const QString &text, const QString &origin);

    /// @brief Desde dónde empieza un flujo nuevo. Sin @p lastEventId solo oye lo que pase desde ahora; con él, lo reciente que no mandó @p device.
    Resumed resume(std::optional<qint64> lastEventId, const QString &device);

    qint64 seq() const;

    /// @brief Los eventos tras @p seq, del más viejo al más nuevo, sin los que mandó @p device.
    QList<Event> since(qint64 seq, const QString &device);

    /// @brief true si el evento @p seq sigue guardado.
    bool stillQueued(qint64 seq);

signals:
    /// @brief Se publicó un evento.
    void emitted();

private:
    std::function<qint64()> clock_;
    QList<Event> events_;
    mutable QMutex lock_;
    qint64 seq_ = 0;

    QList<Event> after(qint64 seq, const QString &device) const;
    void removeExpired();
};

#endif
