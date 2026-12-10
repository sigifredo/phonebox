

#ifndef PUSHSTORE_HPP
#define PUSHSTORE_HPP

// qt
#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

/**
 * @brief Lo que entra al agente desde fuera (scripts, CI, Home Assistant, cron) por los webhooks, y una cola corta de eventos para el teléfono.
 *
 * Los valores empujados sobreviven a un reinicio (`data.json` junto a `config.json`); los eventos (avisos, cambios de página, recargas) solo viven en memoria.
 * Cada cambio de un valor genera un evento `push` con la versión anterior y la nueva, para que el teléfono lo aplique en cadena; si nota que la cadena
 * se rompió, vuelve a pedir `/api/push`.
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

    /// @brief Un valor empujado: cuándo llegó y cuándo vence (0 si no vence).
    struct Item
    {
        QJsonValue data = QJsonValue(QJsonValue::Undefined);
        qint64 at = 0;
        qint64 expiresAt = 0;
    };

    /// @brief @p dataPath es donde se guardan los valores (vacío: solo en memoria).
    explicit PushStore(const QString &dataPath = {}, QObject *parent = nullptr);

    /// @brief Guarda lo pendiente.
    ~PushStore() override;

    /// @brief Anidamiento máximo de un valor. El resto del límite lo usan los sobres con que viaja.
    static constexpr int MaxDepth = 32;

    /// @brief Eventos que se conservan; el resto se descarta empezando por los más viejos.
    static constexpr int MaxEvents = 50;

    /// @brief Valores que se guardan a la vez.
    static constexpr int MaxItems = 200;

    /// @brief Borra todos los valores.
    void clear();

    /// @brief Los ids de `?device=` que parecen los que mandan los teléfonos (letras y dígitos, hasta 32), sin repetir.
    static QStringList deviceIds(const QStringList &values);

    /// @brief El valor de @p key, o un `Item` sin datos (`data.isUndefined()`) si no está o venció.
    Item get(const QString &key) const;

    /// @brief Guarda un evento y avisa con `emitted()` para que las conexiones vivas lo entreguen enseguida.
    Event publish(const QString &kind, const QJsonValue &data = {});

    /// @brief Si el teléfono que mandó @p device (X-PhoneBox-Device) recibe @p event. Un `goto` con lista de `devices` solo llega a esos.
    static bool reaches(const Event &event, const QString &device);

    /// @brief Quita un valor. false si no estaba.
    bool remove(const QString &key);

    /// @brief Número del último evento: un teléfono recién iniciado no repite los avisos viejos.
    qint64 seq() const;

    /// @brief Guarda @p data bajo @p key. @p ttlSec segundos de vida (0 o menos: no vence; si falta se usa el campo `ttl` del valor). Devuelve el error, o vacío.
    QString set(const QString &key, const QJsonValue &data, int ttlSec = 0);

    /// @brief Eventos después de @p seq y de menos de un minuto (un teléfono que estuvo ausente no recibe una avalancha).
    QList<Event> since(qint64 seq) const;

    /// @brief Los valores vigentes como `{clave: {data, at, expiresAt}}`.
    QJsonObject snapshot() const;

    static QJsonObject toJson(const Event &event);

    /// @brief `{data, at, expiresAt}` de un valor.
    static QJsonObject toJson(const Item &item);

    /// @brief true si @p key sirve de clave (1 a 64 letras, dígitos, `.`, `_` o `-`).
    static bool validKey(const QString &key);

    /// @brief Cambia cada vez que un valor empujado cambia o vence.
    qint64 version() const;

signals:
    /// @brief Se guardó un evento.
    void emitted();

private:
    QString dataPath_;
    QList<Event> events_;
    QHash<QString, Item> items_;
    mutable QMutex lock_;
    QTimer purgeTimer_;
    QTimer saveTimer_;
    qint64 seq_ = 0;
    qint64 version_ = 0;

    Event enqueue(const QString &kind, const QJsonValue &data);
    void load();
    qint64 nextVersion() const;
    void save();

private slots:
    void purgeExpired();
};

#endif
