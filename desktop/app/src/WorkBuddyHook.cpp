

// own
#include <WorkBuddyHook.hpp>

// qt
#include <QDir>

bool WorkBuddyHook::allowed(const ConfigStore &config)
{
    if (!config.get().value(QStringLiteral("workBuddy")).toObject().value(QStringLiteral("phoneApprovals")).toBool(false))
        return false;

    for (const QJsonObject &widget : config.widgets(QStringLiteral("sessions")))
        if (widget.value(QStringLiteral("options")).toObject().value(QStringLiteral("workBuddyApprovals")).toBool(false))
            return true;

    return false;
}

QString WorkBuddyHook::configure(bool install, int port, int timeoutSec) { return ClaudeHook::configure(install, port, timeoutSec, settingsPath(), QLatin1String(Endpoint)); }

QString WorkBuddyHook::handle(const QJsonObject &input, const ClaudeHook::Settings &settings, const ConfigStore &config, ClaudeHook::Environment &environment, ClaudeHook::Output output)
{
    return ClaudeHook::permissionFor(QStringLiteral("WorkBuddy"), allowed(config), input, settings, environment, [&config, output](const QJsonObject &value) {
        // Un widget puede apagarse mientras el teléfono decide.
        output(allowed(config) ? value : QJsonObject());
    });
}

bool WorkBuddyHook::installed() { return ClaudeHook::installed(settingsPath(), QLatin1String(Endpoint)); }

QString WorkBuddyHook::settingsPath() { return QDir::homePath() + QStringLiteral("/.workbuddy/settings.json"); }
