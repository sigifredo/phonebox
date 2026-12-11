

#ifndef CAMERAFEEDS_HPP
#define CAMERAFEEDS_HPP

// own
#include <JpegSplitter.hpp>

// qt
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>

class ConfigStore;

/**
 * @brief Las cámaras del widget Cámara: la última imagen de cada una (RTSP leído con ffmpeg), en JPEG.
 *
 * Una cámara solo corre mientras alguien la pide y se para 10 s después de la última petición. Si ffmpeg se cae o deja de dar imágenes se reinicia con espera
 * creciente. La pantalla del equipo como cámara es de Windows y aquí se rechaza.
 */
class CameraFeeds : public QObject
{
    Q_OBJECT

public:
    /// @brief Por dónde llega la petición: el puerto local, el USB o el Wi-Fi.
    enum class Route
    {
        Local,
        Usb,
        Wifi
    };

    /// @brief La respuesta de `/api/camera`: el código HTTP, la imagen si hay y el estado (`live`, `starting`, `unreachable`, `login`, `no-picture`, `no-ffmpeg`, `pick`...).
    struct Answer
    {
        QByteArray jpeg;
        QString state;
        int status = 503;
    };

    explicit CameraFeeds(const ConfigStore &config, QObject *parent = nullptr);

    ~CameraFeeds() override;

    static constexpr int DefaultFps = 5;
    static constexpr qint64 FreshMs = 5000;
    static constexpr qint64 KeepMs = 10000;
    static constexpr qint64 MaxBackoffMs = 60000;
    static constexpr int MaxFps = 10;
    static constexpr int MaxRunning = 4;
    static constexpr qint64 StallMs = 20000;

    /// @brief Los argumentos de ffmpeg para @p source (`rtsp_transport`, ritmo y reducción a 1280 de ancho).
    static QStringList arguments(const QJsonObject &source);

    /// @brief El estado que dice un mensaje de error de ffmpeg.
    static QString classify(const QString &error);

    /// @brief La última imagen de la cámara que muestra el widget @p widgetKey. Con @p fresh no responde 204 si ya la tenía.
    Answer frame(const QString &device, const QString &widgetKey, bool fresh, Route route, bool screenSign);

    /// @brief El mensaje de error sin la dirección de la cámara ni sus claves.
    static QString mask(const QString &text, const QString &url);

    /// @brief true si @p url es una dirección `rtsp://` o `rtsps://` con servidor.
    static bool validUrl(const QString &url);

private:
    struct Feed
    {
        qint64 backoff = 0;
        QByteArray frame;
        qint64 frameAt = 0;
        qint64 frameSeq = 0;
        bool gotFrame = false;
        QString lastError;
        QProcess *process = nullptr;
        qint64 retryAt = 0;
        QHash<QString, qint64> served;
        QJsonObject source;
        JpegSplitter *splitter = nullptr;
        qint64 startedAt = 0;
        QString state = QStringLiteral("starting");
        qint64 wantedUntil = 0;
    };

    const ConfigStore &config_;
    QHash<QString, Feed> feeds_;
    QTimer timer_;

    void start(const QString &id, Feed &feed);
    void stop(const QString &id);

private slots:
    void tick();
};

#endif
