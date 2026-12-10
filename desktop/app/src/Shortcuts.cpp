

// own
#include <KeySender.hpp>
#include <Shortcuts.hpp>
#include <ShortcutValues.hpp>
#include <WakeOnLan.hpp>

// qt
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QMutex>
#include <QMutexLocker>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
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

    /// @brief Ejecuta un programa del sistema y espera a que termine. Devuelve el motivo del fallo, o vacío.
    QString runTool(const QString &program, const QStringList &arguments)
    {
        const QString path = QStandardPaths::findExecutable(program);

        if (path.isEmpty())
            return QStringLiteral("%1 was not found").arg(program);

        QProcess process;

        process.start(path, arguments);

        if (!process.waitForFinished(5000))
        {
            process.kill();

            return QStringLiteral("%1 did not answer").arg(program);
        }

        return process.exitCode() == 0 ? QString() : QStringLiteral("%1 failed").arg(program);
    }

    QString lockScreen()
    {
#if defined(Q_OS_WIN)
        return runTool(QStringLiteral("rundll32.exe"), {QStringLiteral("user32.dll,LockWorkStation")});
#elif defined(Q_OS_MACOS)
        return runTool(QStringLiteral("pmset"), {QStringLiteral("displaysleepnow")});
#else
        const QString error = runTool(QStringLiteral("loginctl"), {QStringLiteral("lock-session")});

        return error.isEmpty() ? QString() : runTool(QStringLiteral("xdg-screensaver"), {QStringLiteral("lock")});
#endif
    }

    QString monitorOff()
    {
#if defined(Q_OS_WIN)
        return runTool(QStringLiteral("powershell.exe"), {QStringLiteral("-NoProfile"), QStringLiteral("-Command"), QStringLiteral("(Add-Type '[DllImport(\"user32.dll\")]public static extern int SendMessage(int h,int m,int w,int l);' -Name a -Pas)::SendMessage(-1,0x0112,0xF170,2)")});
#elif defined(Q_OS_MACOS)
        return runTool(QStringLiteral("pmset"), {QStringLiteral("displaysleepnow")});
#else
        return runTool(QStringLiteral("xset"), {QStringLiteral("dpms"), QStringLiteral("force"), QStringLiteral("off")});
#endif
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
        const QString error = execute(shortcut, value, config);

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

    const QString error = execute(target(shortcut, on), {}, config);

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

QString Shortcuts::execute(const QJsonObject &shortcut, const QString &value, const QJsonObject &config, int depth)
{
    const QString cmd = expandHome(shortcut.value(QStringLiteral("cmd")).toString().trimmed());
    const QString args = expandHome(shortcut.value(QStringLiteral("args")).toString());
    const QString cwd = expandHome(shortcut.value(QStringLiteral("cwd")).toString());

    if (cmd.isEmpty())
        return QStringLiteral("the shortcut has no command");

    if (cmd == QLatin1String("builtin:wake"))
        return WakeOnLan::wake(args);

    if (cmd == QLatin1String("builtin:keys"))
        return KeySender::sendKeys(args);

    if (cmd == QLatin1String("builtin:text"))
        return KeySender::typeText(args);

    if (cmd == QLatin1String("builtin:macro"))
        return macro(shortcut, config, depth);

    if (cmd == QLatin1String("builtin:lock"))
        return lockScreen();

    if (cmd == QLatin1String("builtin:monitor-off"))
        return monitorOff();

    // Silenciar es la tecla de silencio del sistema: alterna, igual que la del teclado.
    if (cmd == QLatin1String("builtin:mute"))
        return KeySender::sendKeys(QStringLiteral("mute"));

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

QString Shortcuts::macro(const QJsonObject &shortcut, const QJsonObject &config, int depth)
{
    if (depth > 3)
        return QStringLiteral("macros call each other too deeply");

    for (const QJsonValue &stepValue : shortcut.value(QStringLiteral("steps")).toArray())
    {
        const QString step = stepValue.toString();
        const qsizetype colon = step.indexOf(QLatin1Char(':'));
        const QString kind = colon > 0 ? step.left(colon).trimmed().toLower() : QStringLiteral("keys");
        const QString value = colon > 0 ? step.mid(colon + 1).trimmed() : step.trimmed();
        QString error;

        if (kind == QLatin1String("keys"))
        {
            error = KeySender::sendKeys(value);
        }
        else if (kind == QLatin1String("text"))
        {
            error = KeySender::typeText(value);
        }
        else if (kind == QLatin1String("clipboard"))
        {
            if (QGuiApplication::clipboard())
                QGuiApplication::clipboard()->setText(value);
            else
                error = QStringLiteral("there is no clipboard");
        }
        else if (kind == QLatin1String("wait"))
        {
            QThread::msleep(static_cast<unsigned long>(qBound(0, value.toInt(), 10000)));
        }
        else if (kind == QLatin1String("shortcut"))
        {
            const QJsonObject other = findShortcut(config, value);

            error = other.isEmpty() ? QStringLiteral("no such shortcut: %1").arg(value) : execute(other, {}, config, depth + 1);
        }
        else if (kind == QLatin1String("if") || kind == QLatin1String("else") || kind == QLatin1String("endif") || kind == QLatin1String("page") || kind == QLatin1String("paste"))
        {
            error = QStringLiteral("the macro step \"%1:\" is not available in this version of the agent yet").arg(kind);
        }
        else
        {
            error = QStringLiteral("unknown macro step \"%1\" (use keys:, text:, clipboard:, wait: or shortcut:)").arg(step);
        }

        if (!error.isEmpty())
            return error;

        QThread::msleep(40);
    }

    return {};
}
