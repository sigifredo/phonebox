

#ifndef COPILOTAPPROVALS_HPP
#define COPILOTAPPROVALS_HPP

// own
#include <ClaudeHook.hpp>

// qt
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

// std
#include <functional>
#include <utility>

/**
 * @brief La aprobación en el teléfono de GitHub Copilot CLI.
 *
 * El puente de Copilot registra una solicitud (`POST /api/hooks/copilot/permission`), la consulta cada pocos segundos y puede cancelarla; la decisión solo viene del
 * teléfono. Una solicitud que nadie consulta durante quince segundos se cancela (Copilot ya no espera) y su tarjeta desaparece.
 */
class CopilotApprovals : public QObject
{
    Q_OBJECT

public:
    /// @brief Una solicitud registrada.
    struct Entry
    {
        QString approvalId;
        bool cancelled = false;
        qint64 createdAt = 0;
        qint64 decidedAt = 0;
        QString decision;
        qint64 expiresAt = 0;
        qint64 lastPoll = 0;
        QString reason;
        QString session;
        QString status = QStringLiteral("pending");
        QString tool;
    };

    CopilotApprovals(std::function<ClaudeHook::Settings()> settings, ClaudeHook::Environment environment, QObject *parent = nullptr);

    static constexpr int DefaultTimeoutSec = 120;
    static constexpr const char *Endpoint = "/api/hooks/copilot/permission";
    static constexpr int MaxBody = 64 * 1024;
    static constexpr int MaxEntries = 200;
    static constexpr int MaxPending = 20;
    static constexpr const char *Source = "Copilot CLI";

    /// @brief Cancela la solicitud. false si no existe o es de otra sesión.
    bool cancel(const QString &id, const QString &session);

    /// @brief Registra la solicitud de @p body: el código HTTP y la respuesta.
    std::pair<int, QJsonObject> create(const QByteArray &body);

    /// @brief El estado de la solicitud (y cuenta como consulta), o vacío si no existe o es de otra sesión.
    QJsonObject get(const QString &id, const QString &session);

    /// @brief Las últimas cincuenta solicitudes terminadas.
    QJsonObject history() const;

    /// @brief Cuánto sin consulta se da por abandonada una solicitud (milisegundos).
    void setStaleAfterMs(int ms);

    /// @brief La solicitud de Copilot en el formato de `PermissionRequest` de Claude Code.
    static QJsonObject toPermissionRequest(const QString &tool, const QJsonObject &args, const QString &cwd, const QString &session);

private:
    QHash<QString, Entry> entries_;
    ClaudeHook::Environment environment_;
    std::function<ClaudeHook::Settings()> settings_;
    int staleAfterMs_ = 15000;
    QTimer timer_;

    void finish(const QString &id, const QString &status, const QString &decision, const QString &reason);
    void prune();
    QJsonObject status(const QString &id, const Entry &entry) const;
    void sweep();
};

#endif
