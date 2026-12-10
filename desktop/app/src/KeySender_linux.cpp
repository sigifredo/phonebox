

// own
#include <KeySender.hpp>

// qt
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QThread>

namespace
{
    bool wayland()
    {
        const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

        return env.value(QStringLiteral("XDG_SESSION_TYPE")).compare(QStringLiteral("wayland"), Qt::CaseInsensitive) == 0 || (!env.value(QStringLiteral("WAYLAND_DISPLAY")).isEmpty() && env.value(QStringLiteral("DISPLAY")).isEmpty());
    }

    bool has(const char *tool) { return !QStandardPaths::findExecutable(QString::fromLatin1(tool)).isEmpty(); }

    QString run(const QString &program, const QStringList &arguments)
    {
        QProcess process;

        process.start(program, arguments);

        if (!process.waitForFinished(5000))
        {
            process.kill();

            return QStringLiteral("%1 did not answer").arg(program);
        }

        return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0 ? QString() : QStringLiteral("%1 failed").arg(program);
    }

    /// @brief `wtype -M ctrl -M shift -k m -m shift -m ctrl`.
    QStringList wtypeArguments(const KeySender::Combo &combo)
    {
        QStringList arguments;
        QStringList held;

        for (const QString &key : combo)
        {
            if (KeySender::isModifier(key))
            {
                const QString name = key == QLatin1String("win") ? QStringLiteral("logo") : key;

                arguments << QStringLiteral("-M") << name;
                held.prepend(name);
            }
            else
            {
                arguments << QStringLiteral("-k") << KeySender::xdotoolName(key);
            }
        }

        for (const QString &name : held)
            arguments << QStringLiteral("-m") << name;

        return arguments;
    }

    QString missing() { return QStringLiteral("no tool to send keys: install xdotool (X11), or wtype / ydotool (Wayland)"); }
} // namespace

QString KeySender::platformKeys(const QList<Combo> &combos)
{
    const bool onWayland = wayland();
    // Wayland: wtype primero; KDE Plasma y GNOME necesitan ydotool. xdotool solo si no hay ninguna de las dos.
    const bool useWtype = onWayland && has("wtype");
    const bool useXdotool = !useWtype && has("xdotool") && (!onWayland || !has("ydotool"));

    if (!useWtype && !useXdotool)
        return onWayland && has("ydotool") ? QStringLiteral("ydotool needs raw key codes: use wtype or xdotool for key combinations") : missing();

    for (const Combo &combo : combos)
    {
        QString error;

        if (useWtype)
        {
            error = run(QStringLiteral("wtype"), wtypeArguments(combo));
        }
        else
        {
            QStringList names;

            for (const QString &key : combo)
                names.append(KeySender::xdotoolName(key));

            error = run(QStringLiteral("xdotool"), {QStringLiteral("key"), QStringLiteral("--clearmodifiers"), names.join(QLatin1Char('+'))});
        }

        if (!error.isEmpty())
            return error;

        if (combos.size() > 1)
            QThread::msleep(60);
    }

    return {};
}

QString KeySender::platformText(const QString &text)
{
    const bool onWayland = wayland();

    if (onWayland && has("wtype"))
        return run(QStringLiteral("wtype"), {QStringLiteral("--"), text});

    if (onWayland && has("ydotool"))
        return run(QStringLiteral("ydotool"), {QStringLiteral("type"), QStringLiteral("--"), text});

    if (has("xdotool"))
        return run(QStringLiteral("xdotool"), {QStringLiteral("type"), QStringLiteral("--clearmodifiers"), QStringLiteral("--delay"), QStringLiteral("8"), QStringLiteral("--"), text});

    return missing();
}
