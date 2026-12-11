

#ifndef PRIVACYMONITOR_HPP
#define PRIVACYMONITOR_HPP

// qt
#include <QJsonValue>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

// std
#include <functional>

/**
 * @brief ¿Se usa el micrófono o la cámara, y qué app? Para el widget «En el aire» y las reglas.
 *
 * Solo se lee lo que algo usa: sin widget ni regla que lo pida no se mira nada y el estado es `null`. En Linux el micrófono sale de las
 * capturas de ALSA en marcha y la cámara de los procesos (del usuario) con un `/dev/video*` abierto, que es la lectura cara.
 */
class PrivacyMonitor : public QObject
{
    Q_OBJECT

public:
    /// @brief Qué hace falta leer: @p wanted devuelve (micrófono, cámara).
    explicit PrivacyMonitor(std::function<QPair<bool, bool>()> wanted, QObject *parent = nullptr);

    /// @brief De `/proc/asound/.../status`: el pid dueño si la captura está en marcha (`-1` si está en marcha sin dueño, `0` si no corre).
    static int alsaOwner(const QString &status);

    /// @brief Las apps que usan la cámara, o nada.
    QStringList cameraApps() const;

    /// @brief `{mic, camera, micApps, cameraApps}` o `null` si nada lo pide.
    QJsonValue json() const;

    /// @brief Las apps que usan el micrófono, o nada.
    QStringList micApps() const;

    /// @brief Lee una vez (los dos medios que se pidan).
    void refresh();

private:
    QStringList camera_;
    QStringList mic_;
    bool on_ = false;
    QTimer timer_;
    std::function<QPair<bool, bool>()> wanted_;

    static QStringList readCamera();
    static QStringList readMic();
};

#endif
