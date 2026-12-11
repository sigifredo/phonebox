

// own
#include <CodexHook.hpp>

// qt
#include <QDir>

QString CodexHook::configure(bool install, int port, int timeoutSec) { return ClaudeHook::configure(install, port, timeoutSec, hooksPath(), QLatin1String(Endpoint)); }

QString CodexHook::handle(const QJsonObject &input, const ClaudeHook::Settings &settings, ClaudeHook::Environment &environment, ClaudeHook::Output output)
{
    // Codex nombra sus sesiones por el archivo de la conversación, no por el hilo: el proyecto sale de `cwd`.
    return ClaudeHook::permissionFor(QStringLiteral("Codex"), settings.phoneApprovals, input, settings, environment, output);
}

QString CodexHook::hooksPath()
{
    // Codex guarda sus ganchos en CODEX_HOME si está puesto, y si no en ~/.codex.
    const QString home = qEnvironmentVariable("CODEX_HOME");

    return (home.isEmpty() ? QDir::homePath() + QStringLiteral("/.codex") : home) + QStringLiteral("/hooks.json");
}

bool CodexHook::installed() { return ClaudeHook::installed(hooksPath(), QLatin1String(Endpoint)); }
