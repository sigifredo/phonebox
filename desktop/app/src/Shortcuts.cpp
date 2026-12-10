

// own
#include <Shortcuts.hpp>
#include <ShortcutValues.hpp>
#include <WakeOnLan.hpp>

// qt
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QMutex>
#include <QMutexLocker>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#define CLASS_NAME "Shortcuts"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"
#define PHONEBOX_WARNING() qWarning().noquote() << "[" CLASS_NAME "]"

namespace
{
    QHash<QString, bool> remembered;
    QMutex rememberedLock;

    QJsonObject findShortcut(const QJsonObject &config, const QString &id)
    {
        for (const QJsonValue &value : config.value(QStringLiteral("shortcuts")).toArray())
            if (value.toObject().value(QStringLiteral("id")).toString() == id)
                return value.toObject();

        return {};
    }

    /// @brief Una dirección con esquema (`https://...`, `spotify:`, `ms-settings:`), no una ruta de Windows como `C:\...`.
    bool isAddress(const QString &text)
    {
        static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]+:"));

        return scheme.match(text).hasMatch() && !text.startsWith(QStringLiteral("shell:"), Qt::CaseInsensitive);
    }

    bool isToggle(const QJsonObject &shortcut) { return shortcut.value(QStringLiteral("toggle")).toBool(); }

    /// @brief Lo que se ejecuta: el principal, o el de apagado de un atajo encendido/apagado que está encendido.
    QJsonObject target(const QJsonObject &shortcut, bool on)
    {
        if (!on)
            return shortcut;

        const QJsonValue offCmd = shortcut.value(QStringLiteral("offCmd"));
        const QJsonValue offArgs = shortcut.value(QStringLiteral("offArgs"));

        if (offCmd.isNull() && offArgs.isNull())
            return shortcut;
        if (offCmd.isUndefined() && offArgs.isUndefined())
            return shortcut;

        QJsonObject copy = shortcut;

        copy[QStringLiteral("cmd")] = offCmd.isString() ? offCmd.toString() : shortcut.value(QStringLiteral("cmd")).toString();
        copy[QStringLiteral("args")] = offArgs.isString() ? offArgs : QJsonValue(QJsonValue::Null);

        return copy;
    }
} // namespace

QString Shortcuts::expandHome(const QString &text)
{
    const QString home = QDir::homePath();

    if (text == QLatin1String("~") || text.startsWith(QStringLiteral("~/")))
        return home + text.mid(1);

    QString out = text;

    return out.replace(QStringLiteral(" ~/"), QLatin1Char(' ') + home + QLatin1Char('/'));
}

QString Shortcuts::run(const QJsonObject &config, const QString &id, bool hold, const QString &value)
{
    QJsonObject shortcut = findShortcut(config, id);

    if (shortcut.isEmpty())
        return QStringLiteral("no such shortcut: %1").arg(id);

    // Una pulsación larga ejecuta el atajo que ese botón nombra (un solo salto: la pulsación larga de aquel no se sigue).
    if (hold)
    {
        const QString heldId = shortcut.value(QStringLiteral("longPress")).toString();
        const QJsonObject held = findShortcut(config, heldId);

        if (heldId.isEmpty() || held.isEmpty())
            return QStringLiteral("shortcut %1 has no long press").arg(id);

        shortcut = held;
    }

    const QString key = shortcut.value(QStringLiteral("id")).toString();

    if (!isToggle(shortcut))
    {
        const QString error = execute(shortcut, value);

        if (error.isEmpty())
            PHONEBOX_INFO() << "atajo:" << shortcut.value(QStringLiteral("label")).toString();
        else
            PHONEBOX_WARNING() << "el atajo" << shortcut.value(QStringLiteral("label")).toString() << "falló:" << error;

        return error;
    }

    bool on = false;

    {
        QMutexLocker locker(&rememberedLock);

        on = remembered.value(key, false);
    }

    const QString error = execute(target(shortcut, on));

    if (!error.isEmpty())
    {
        PHONEBOX_WARNING() << "el atajo" << shortcut.value(QStringLiteral("label")).toString() << "falló:" << error;

        return error;
    }

    QMutexLocker locker(&rememberedLock);

    remembered.insert(key, !on);
    PHONEBOX_INFO() << "atajo:" << shortcut.value(QStringLiteral("label")).toString();

    return {};
}

QJsonObject Shortcuts::states(const QJsonObject &config)
{
    QJsonObject map;
    QMutexLocker locker(&rememberedLock);

    for (const QJsonValue &value : config.value(QStringLiteral("shortcuts")).toArray())
    {
        const QJsonObject shortcut = value.toObject();
        const QString id = shortcut.value(QStringLiteral("id")).toString();

        if (isToggle(shortcut))
            map[id] = remembered.value(id, false);
    }

    return map;
}

QString Shortcuts::execute(const QJsonObject &shortcut, const QString &value)
{
    const QString cmd = expandHome(shortcut.value(QStringLiteral("cmd")).toString().trimmed());
    const QString args = expandHome(shortcut.value(QStringLiteral("args")).toString());
    const QString cwd = expandHome(shortcut.value(QStringLiteral("cwd")).toString());

    if (cmd.isEmpty())
        return QStringLiteral("the shortcut has no command");

    if (cmd == QLatin1String("builtin:wake"))
        return WakeOnLan::wake(args);

    if (cmd.startsWith(QStringLiteral("builtin:")))
        return QStringLiteral("%1 is not available in this version of the agent yet").arg(cmd);

    if (!value.isEmpty() && !(ShortcutValues::isAddress(cmd) && cmd.contains(ShortcutValues::placeholder())) && ShortcutValues::program(cmd, cwd).isEmpty())
        return QStringLiteral("this shortcut takes no value");

    if (isAddress(cmd))
    {
        // El número va dentro de la propia dirección: el sistema no pasa argumentos.
        QString address = cmd;

        address.replace(ShortcutValues::placeholder(), value);

        return QDesktopServices::openUrl(QUrl::fromUserInput(address)) ? QString() : QStringLiteral("could not open the address");
    }

    QString program = cmd;

    if (!QFileInfo(program).isAbsolute() || !QFileInfo(program).isFile())
    {
        const QString found = QStandardPaths::findExecutable(cmd);

        if (!found.isEmpty())
            program = found;
    }

    const QFileInfo info(program);

    if (info.isFile() && info.isExecutable())
    {
        // Con rango, el número es un argumento propio; sin él, `{value}` se omite.
        const QStringList arguments = args.contains(ShortcutValues::placeholder()) || !value.isEmpty() ? ShortcutValues::arguments(args, value) : QProcess::splitCommand(args);

        if (QProcess::startDetached(program, arguments, cwd))
            return {};

        return QStringLiteral("could not start the program");
    }

    // Un archivo o una carpeta: se abre con el programa asociado.
    if (info.exists())
        return QDesktopServices::openUrl(QUrl::fromLocalFile(info.absoluteFilePath())) ? QString() : QStringLiteral("could not open the file");

    return QStringLiteral("the program was not found");
}
