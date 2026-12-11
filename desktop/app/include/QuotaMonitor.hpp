

#ifndef QUOTAMONITOR_HPP
#define QUOTAMONITOR_HPP

// qt
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QTimer>

// std
#include <functional>
#include <optional>

/**
 * @brief Cuánto queda de la cuota de cada servicio de IA, para las tarjetas de cuota del panel.
 *
 * Claude Code se lee de la API de uso de Anthropic con la sesión que Claude Code guarda en `~/.claude/.credentials.json` (solo lectura: la ficha nunca sale de
 * este equipo salvo hacia Anthropic); Codex, de los límites que anota en sus archivos de sesión. Las consultas respetan lo que el servidor pide
 * (`Retry-After`) y no se repiten antes de tiempo.
 */
class QuotaMonitor : public QObject
{
    Q_OBJECT

public:
    /// @brief Un límite de una cuota (la sesión de 5 horas, la semana...).
    struct Limit
    {
        std::optional<double> deltaPercent;
        std::optional<double> expectedPercent;
        QString label;
        std::optional<bool> paceOnTrack;
        double percent = 0;
        QString resetDescription;
        std::optional<qint64> resetsAt;
        QString severity = QStringLiteral("normal");
        std::optional<qint64> windowSec;
    };

    /// @brief Lo que Codex anotó de la última sesión: modelo y tokens.
    struct CodexUsage
    {
        std::optional<qint64> contextWindow;
        QString effort;
        std::optional<qint64> lastInput;
        std::optional<qint64> lastOutput;
        QString model;
        std::optional<qint64> totalCached;
        std::optional<qint64> totalInput;
        std::optional<qint64> totalOutput;
        std::optional<qint64> totalReasoning;
        std::optional<qint64> totalTokens;
        qint64 updatedAt = 0;
    };

    /// @brief Un servicio con sus límites.
    struct Provider
    {
        std::optional<CodexUsage> codex;
        QString error;
        QString extra;
        QString id;
        QList<Limit> limits;
        QString name;
        QString plan;
        QString source = QStringLiteral("local");
        std::optional<qint64> updatedAt;
    };

    /// @brief Dónde buscar (así se prueba sin tocar la carpeta del usuario).
    struct Paths
    {
        QString cache;
        QString claudeCredentials;
        QString codexSessions;
    };

    explicit QuotaMonitor(QObject *parent = nullptr);
    QuotaMonitor(const Paths &paths, QObject *parent = nullptr);

    /// @brief Una consulta de Claude con una respuesta ya recibida (pruebas). Devuelve false si no se reconoció.
    bool applyClaudeReply(const QString &plan, const QJsonObject &reply, qint64 now);

    /// @brief Cuánto esperar antes de la siguiente consulta a Anthropic.
    static qint64 claudeDelayMs(bool ok, int failures, qint64 retryAfterMs);

    /// @brief El texto extra de la cuota de Claude (uso extra encendido, límite alcanzado).
    static QString claudeExtra(const QJsonObject &reply);

    /// @brief Los límites de la respuesta de uso de Anthropic (formato nuevo `limits`, el antiguo `five_hour`/`seven_day` o el gasto mensual).
    static QList<Limit> claudeLimits(const QJsonObject &reply);

    /// @brief El nombre que se muestra del plan de Claude a partir de `subscriptionType` y `rateLimitTier`.
    static QString claudePlan(const QString &subscription, const QString &tier);

    /// @brief Lee la cuota de Codex de la última sesión con límites anotados.
    std::optional<Provider> readCodex() const;

    /// @brief Pone a cero los límites que ya se reiniciaron.
    static Provider rolled(const Provider &provider, qint64 now);

    /// @brief Los servicios, con los límites ya vencidos puestos a cero. `now` en milisegundos.
    QJsonArray snapshot(qint64 now) const;

    /// @brief Toca la red y los archivos una vez (para la prueba de arranque: normalmente lo hace el temporizador).
    void tick(qint64 now);

    /// @brief Una cuota en el formato del teléfono.
    static QJsonObject toJson(const Provider &provider);

private:
    enum class Result
    {
        Failed,
        Limited,
        Offline,
        Ok,
        Refused,
        Unrecognized
    };

    bool awaitingToken_ = false;
    std::optional<Provider> claude_;
    QString claudeRefused_;
    qint64 claudeRefusedAt_ = 0;
    qint64 credsReadAt_ = 0;
    int failures_ = 0;
    bool fetching_ = false;
    QNetworkAccessManager network_;
    qint64 nextAt_ = 0;
    int offline_ = 0;
    Paths paths_;
    QTimer timer_;

    void fetchClaude(const QString &plan, const QString &token, const QString &print, qint64 now);
    void finishClaude(Result result, const QString &plan, const QString &print, qint64 now, qint64 retryAfterMs);
    Provider keep(const QString &plan, const QString &error) const;
    std::optional<Provider> readCache(qint64 now) const;
    void saveCache() const;
    void tickClaude(qint64 now);
};

#endif
