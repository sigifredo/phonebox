

#ifndef SESSIONMONITOR_HPP
#define SESSIONMONITOR_HPP

// qt
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

// std
#include <functional>
#include <optional>

/**
 * @brief Las sesiones de agentes de IA que corren en este equipo (Claude Code, Codex), leídas de los archivos que cada uno deja en su carpeta, para la tarjeta
 * «sesiones» del panel y el evento `work` del flujo.
 *
 * Se vuelve a leer cada dos segundos. Los títulos de las conversaciones son lo que el usuario escribe: solo se leen y se mandan con su ajuste encendido.
 */
class SessionMonitor : public QObject
{
    Q_OBJECT

public:
    /// @brief Lo que el teléfono muestra de una sesión.
    struct Session
    {
        std::optional<qint64> cachedInputTokens;
        std::optional<qint64> codexCompletedAt;
        std::optional<qint64> contextWindow;
        std::optional<QString> effort;
        QString id;
        std::optional<qint64> inputTokens;
        std::optional<qint64> lastInputTokens;
        std::optional<QString> lastTool;
        std::optional<QString> model;
        QString name;
        std::optional<QString> outcome;
        std::optional<qint64> outputTokens;
        std::optional<qint64> pid;
        QString project;
        std::optional<qint64> reasoningTokens;
        qint64 since = 0;
        qint64 startedAt = 0;
        QString status;
        std::optional<QString> title;
        QString tool;
        std::optional<qint64> totalTokens;
        std::optional<qint64> turnStartedAt;
        std::optional<QString> waitingFor;
    };

    /// @brief Lo que las lecturas necesitan del entorno (así se prueban sin tocar la carpeta del usuario).
    struct Sources
    {
        QString claudeDir;
        QString codexDir;
        std::function<bool(qint64 pid, const QString &procStart)> alive;
    };

    explicit SessionMonitor(std::function<QJsonObject()> config, QObject *parent = nullptr);

    /// @brief El título de la conversación de Claude Code (el que le puso el usuario o Claude), o nada.
    static QString claudeTitle(const QString &claudeDir, const QString &cwd, const QString &sessionId);

    /// @brief Las carpetas de este usuario: `~/.claude`, `~/.codex/sessions` y la comprobación de procesos de `/proc`.
    static Sources defaultSources();

    /// @brief true si @p cwd es una sesión de fondo de claude-mem, que no es trabajo del usuario.
    static bool isClaudeMemObserver(const QString &cwd);

    /// @brief true si @p cwd es el directorio de sondeo de CodexBar, que no es trabajo del usuario.
    static bool isCodexBarProbe(const QString &cwd);

    /// @brief Lee las sesiones de Claude Code de @p claudeDir (`sessions/*.json`).
    static QList<Session> readClaude(const Sources &sources, bool titles);

    /// @brief Lee las sesiones de Codex de @p codexDir (`rollout-*.jsonl` de las últimas tres horas).
    QList<Session> readCodex(const Sources &sources);

    /// @brief Fija las sesiones a mano (pruebas).
    void setSessions(const QList<Session> &sessions);

    /// @brief Las sesiones visibles con los ajustes de títulos aplicados.
    QList<Session> snapshot() const;

    /// @brief Una sesión en el formato del teléfono.
    static QJsonObject toJson(const Session &session);

    /// @brief Lo que muestra el teléfono: las sesiones, el estado de GitHub y de WorkBuddy, el avance y los cambios.
    QJsonObject workJson(bool workBuddyInstalled, const QJsonObject &config) const;

private:
    struct CodexDetails
    {
        std::optional<qint64> cachedInputTokens;
        qint64 completedAt = 0;
        std::optional<qint64> contextWindow;
        std::optional<QString> effort;
        std::optional<qint64> inputTokens;
        std::optional<qint64> lastActivityAt;
        std::optional<qint64> lastInputTokens;
        std::optional<QString> lastTool;
        QString lifecycle;
        std::optional<QString> model;
        std::optional<qint64> outputTokens;
        std::optional<qint64> reasoningTokens;
        std::optional<qint64> totalTokens;
        std::optional<qint64> turnStartedAt;
    };

    struct CodexEntry
    {
        bool autoReview = false;
        QString cwd;
        CodexDetails details;
        qint64 length = -1;
        QDateTime written;
    };

    QHash<QString, CodexEntry> codex_;
    std::function<QJsonObject()> config_;
    QList<Session> sessions_;
    QTimer timer_;

    void refresh();
};

#endif
