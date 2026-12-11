

#ifndef NOTIFICATIONBRIDGE_HPP
#define NOTIFICATIONBRIDGE_HPP

// own
#include <ClipboardBridge.hpp>

// qt
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

// std
#include <functional>

/**
 * @brief Muestra en este equipo las notificaciones del teléfono mientras «Puente con el teléfono» lo permita (`notify-send` en Linux).
 *
 * Recibir solo encola: un trabajador publica de a una, sin que una notificación lenta bloquee una petición. Un mismo aviso repetido se ignora,
 * una app que manda más de 10 en 10 s se resume en «N más de App», y un código de acceso se copia al portapapeles si «copiar códigos» está
 * encendido. El texto vive solo en memoria y nunca se escribe en el registro.
 */
class NotificationBridge : public QObject
{
    Q_OBJECT

public:
    /// @brief Una notificación del teléfono.
    struct Phone
    {
        QString app;
        QString category;
        QString key;
        QString package;
        QString text;
        qint64 time = 0;
        QString title;
    };

    /// @brief Qué pasó al recibirla.
    enum class Result
    {
        Queued,
        Duplicate,
        Off
    };

    /// @brief Lo que se publica.
    struct Post
    {
        QString body;
        QString subtitle;
        QString title;
    };

    /// @brief @p settings da `notifications` y `copyCodes`; @p show publica un aviso; @p clock da la hora en milisegundos.
    NotificationBridge(ClipboardBridge *clipboard, std::function<QPair<bool, bool>()> settings, std::function<void(const Post &)> show, std::function<qint64()> clock = {}, QObject *parent = nullptr);

    static constexpr int BurstLimit = 10;
    static constexpr qint64 BurstWindowMs = 10000;
    static constexpr int MaxApp = 100;
    static constexpr int MaxQueued = 50;
    static constexpr int MaxText = 2000;
    static constexpr int MaxTitle = 200;

    /// @brief Publica lo encolado y los resúmenes vencidos.
    void drain();

    /// @brief true si el puente de notificaciones está encendido.
    bool enabled() const;

    /// @brief Encola la notificación @p phone del teléfono @p device.
    Result receive(const Phone &phone, const QString &device);

    /// @brief Publica de verdad con `notify-send`.
    static void showWithNotifySend(const Post &post);

    /// @brief true si este sistema sabe mostrar notificaciones.
    static bool supported();

private:
    /// @brief Por app: cuándo pasó cada aviso dentro de la ventana, y cuántos se retuvieron desde @p heldSince.
    struct Window
    {
        int held = 0;
        qint64 heldSince = 0;
        QList<qint64> times;
    };

    ClipboardBridge *clipboard_;
    std::function<qint64()> clock_;
    QTimer drainTimer_;
    QList<Post> queue_;
    QHash<QString, QString> seen_;
    QStringList seenOrder_;
    std::function<QPair<bool, bool>()> settings_;
    std::function<void(const Post &)> show_;
    QHash<QString, Window> windows_;

    static QString cut(const QString &text, int max);
};

#endif
