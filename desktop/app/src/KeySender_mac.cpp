

// own
#include <KeySender.hpp>

// qt
#include <QProcess>
#include <QThread>

namespace
{
    QString osascript(const QString &script)
    {
        QProcess process;

        process.start(QStringLiteral("/usr/bin/osascript"), {QStringLiteral("-e"), script});

        if (!process.waitForFinished(5000))
        {
            process.kill();

            return QStringLiteral("osascript did not answer");
        }

        if (process.exitCode() == 0)
            return {};

        // 1002 / 1743: macOS no deja mandar teclas sin el permiso de Accesibilidad.
        const QString error = QString::fromUtf8(process.readAllStandardError());

        return error.contains(QStringLiteral("1002")) || error.contains(QStringLiteral("not allowed")) ? KeySender::accessibilityHint() : QStringLiteral("osascript failed");
    }

    QString quote(const QString &text)
    {
        QString out = text;

        out.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""));

        return QLatin1Char('"') + out + QLatin1Char('"');
    }
} // namespace

QString KeySender::platformKeys(const QList<Combo> &combos)
{
    for (const Combo &combo : combos)
    {
        QStringList modifiers;
        QString key;

        for (const QString &part : combo)
        {
            if (part == QLatin1String("ctrl"))
                modifiers << QStringLiteral("control down");
            else if (part == QLatin1String("shift"))
                modifiers << QStringLiteral("shift down");
            else if (part == QLatin1String("alt"))
                modifiers << QStringLiteral("option down");
            else if (part == QLatin1String("win"))
                modifiers << QStringLiteral("command down");
            else
                key = part;
        }

        QString action;

        if (key.isEmpty())
            return QStringLiteral("a combination needs a key besides Ctrl / Shift / Alt / Win");

        if (key.size() == 1)
            action = QStringLiteral("keystroke %1").arg(quote(key));
        else if (macCode(key) >= 0)
            action = QStringLiteral("key code %1").arg(macCode(key));
        else
            return QStringLiteral("the key \"%1\" cannot be sent on macOS").arg(key);

        if (!modifiers.isEmpty())
            action += QStringLiteral(" using {%1}").arg(modifiers.join(QStringLiteral(", ")));

        const QString error = osascript(QStringLiteral("tell application \"System Events\" to %1").arg(action));

        if (!error.isEmpty())
            return error;

        if (combos.size() > 1)
            QThread::msleep(60);
    }

    return {};
}

QString KeySender::platformText(const QString &text) { return osascript(QStringLiteral("tell application \"System Events\" to keystroke %1").arg(quote(text))); }
