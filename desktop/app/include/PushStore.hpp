

#ifndef PUSHSTORE_HPP
#define PUSHSTORE_HPP

// qt
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QStringList>

/**
 * @brief Una cola corta de eventos para el teléfono (avisos, cambios de página, recargas) y la versión de los datos empujados.
 *
 * Los eventos solo viven en memoria. En esta etapa no hay valores empujados desde fuera (webhooks): `version()` existe para que
 * `/api/state` y `/api/push` ya tengan la forma que espera el teléfono.
 */
class PushStore : public QObject
{
    Q_OBJECT

public:
    /// @brief Un evento para el teléfono. `kind` es notify, goto, back, refresh, reload, approval, approval-done o push.
    struct Event
    {
        qint64 seq = 0;
        QString kind;
        QJsonValue data;
        qint64 at = 0;
    };

    /// @brief Eventos que se conservan; el resto se descarta empezando por los más viejos.
    static constexpr int MaxEvents = 50;

    explicit PushStore(QObject *parent = nullptr);

    /// @brief Guarda un evento y avisa con `emitted()` para que las conexiones vivas lo entreguen enseguida.
    Event publish(const QString &kind, const QJsonValue &data = {});

    /// @brief Eventos después de @p seq y de menos de un minuto (un teléfono que estuvo ausente no recibe una avalancha).
    QList<Event> since(qint64 seq) const;

    /// @brief Número del último evento: un teléfono recién iniciado no repite los avisos viejos.
    qint64 seq() const;

    /// @brief Cambia cada vez que un valor empujado cambia o vence.
    qint64 version() const;

    /// @brief Si el teléfono que mandó @p device (X-PhoneBox-Device) recibe @p event. Un `goto` con lista de `devices` solo llega a esos.
    static bool reaches(const Event &event, const QString &device);

    /// @brief Los ids de `?device=` que parecen los que mandan los teléfonos (letras y dígitos, hasta 32), sin repetir.
    static QStringList deviceIds(const QStringList &values);

    static QJsonObject toJson(const Event &event);

signals:
    /// @brief Se guardó un evento.
    void emitted();

private:
    mutable QMutex lock_;
    QList<Event> events_;
    qint64 seq_ = 0;
    qint64 version_ = 0;
};

#endif
