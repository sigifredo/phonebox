

#ifndef LLAMASWAPMONITOR_HPP
#define LLAMASWAPMONITOR_HPP

// qt
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUrl>

// std
#include <functional>
#include <optional>

class QNetworkReply;

/**
 * @brief El estado de un servidor llama-swap (un enrutador de modelos locales): modelos cargados, velocidad, actividad de hoy y las peticiones en curso.
 *
 * Consulta el servidor cada cierto tiempo (`llamaSwap.refreshSeconds`) y mantiene abierto su flujo de eventos para las peticiones en curso. Del teléfono solo
 * sale lo que el widget muestra: de cada petición, el id, el modelo y cuánto lleva; nunca la ruta ni los bytes.
 */
class LlamaSwapMonitor : public QObject
{
    Q_OBJECT

public:
    /// @brief Una petición en curso.
    struct Inflight
    {
        qint64 elapsedMs = 0;
        QString id;
        QString model;
        QString path;
        qint64 respBytes = 0;
    };

    /// @brief La actividad de hoy leída del servidor.
    struct Activity
    {
        std::optional<qint64> inputTokens;
        QDateTime lastRequestAt;
        std::optional<qint64> outputTokens;
        std::optional<int> requests;
        std::optional<double> tps;
    };

    LlamaSwapMonitor(std::function<QJsonObject()> config, QObject *parent = nullptr);

    static constexpr int ActivityWindow = 999;
    static constexpr int MaxActivityPages = 20;
    static constexpr qint64 MaxInflightAgeMs = 3600LL * 1000;

    /// @brief Lee la actividad de hoy de las páginas de `api/metrics/activity` ya recibidas (`pages` en orden), con @p day como el inicio del día. Devuelve la
    /// actividad y si el recuento es completo.
    static std::pair<Activity, bool> activityFrom(const QList<QJsonObject> &pages, const QDateTime &day);

    /// @brief Aplica un evento `inflight` del flujo (`snapshot`, `upsert` o `remove`).
    void applyInflightEvent(const QByteArray &payload);

    /// @brief true si hay una dirección http(s) puesta.
    bool hasAddress() const;

    /// @brief Las peticiones en curso con el tiempo que llevan.
    QList<Inflight> inflight() const;

    /// @brief Lo que muestra el teléfono en `/api/llamaswap`.
    QJsonObject json() const;

    /// @brief Los modelos cargados de la respuesta de `v1/models`.
    static QStringList loadedModels(const QJsonObject &reply);

    /// @brief Pone una dirección a mano (pruebas) y pregunta ya.
    void refreshNow();

private:
    Activity activity_;
    std::function<QJsonObject()> config_;
    bool connected_ = false;
    QString error_;
    QPointer<QNetworkReply> events_;
    QHash<QString, qint64> firstSeen_;
    int generation_ = 0;
    QList<Inflight> inflight_;
    QUrl lastUrl_;
    QStringList loaded_;
    QNetworkAccessManager network_;
    QTimer poll_;
    bool published_ = false;
    int streamBackoffMs_ = 1000;
    QTimer streamTimer_;
    QString version_;

    void fetch(const QUrl &base, const QString &path, int generation, std::function<void(std::optional<QJsonObject>)> done);
    void offline();
    void readActivity(const QUrl &base, int generation, int page, QList<QJsonObject> pages, std::function<void(QList<QJsonObject>)> done);
    void refresh();
    void startStream();
    QUrl url() const;
    void watch();
};

#endif
