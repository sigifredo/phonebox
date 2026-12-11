

// own
#include <Mouse.hpp>

// qt
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>

#if defined(PHONEBOX_HAS_XTEST)
#include <X11/extensions/XTest.h>
#include <X11/Xlib.h>
#endif

namespace
{
    bool wayland()
    {
        const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

        return env.value(QStringLiteral("XDG_SESSION_TYPE")).compare(QStringLiteral("wayland"), Qt::CaseInsensitive) == 0 || (!env.value(QStringLiteral("WAYLAND_DISPLAY")).isEmpty() && env.value(QStringLiteral("DISPLAY")).isEmpty());
    }

    bool tool(const QString &program, const QStringList &arguments)
    {
        if (QStandardPaths::findExecutable(program).isEmpty())
            return false;

        QProcess process;

        process.start(program, arguments);

        return process.waitForFinished(2000) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    }

#if defined(PHONEBOX_HAS_XTEST)
    /// @brief La conexión con X, abierta la primera vez (el hilo principal es el único que la usa).
    Display *display()
    {
        static Display *value = XOpenDisplay(nullptr);

        return value;
    }
#endif

    /// @brief `ydotool click 0x40` (pulsa), `0x80` (suelta); el derecho es 0x41 y 0x81.
    QString ydotoolCode(int button, bool down)
    {
        const int base = button == Mouse::Right ? 1 : 0;

        return QStringLiteral("0x%1").arg((down ? 0x40 : 0x80) | base, 2, 16, QLatin1Char('0'));
    }
} // namespace

bool Mouse::platformButton(int button, bool down)
{
    if (!wayland())
    {
#if defined(PHONEBOX_HAS_XTEST)
        if (Display *x = display())
        {
            XTestFakeButtonEvent(x, static_cast<unsigned int>(button), down ? True : False, CurrentTime);
            XFlush(x);

            return true;
        }
#endif

        return tool(QStringLiteral("xdotool"), {down ? QStringLiteral("mousedown") : QStringLiteral("mouseup"), QString::number(button)});
    }

    // La rueda en Wayland: un paso de `mousemove -w`, y solo al «pulsar» (soltar no hace nada).
    if (button >= 4)
    {
        if (!down)
            return true;

        const bool vertical = button <= 5;
        const int sign = (button == 4 || button == 7) ? 1 : -1;

        return tool(QStringLiteral("ydotool"), {QStringLiteral("mousemove"), QStringLiteral("-w"), QStringLiteral("-x"), QString::number(vertical ? 0 : sign), QStringLiteral("-y"), QString::number(vertical ? sign : 0)});
    }

    return tool(QStringLiteral("ydotool"), {QStringLiteral("click"), ydotoolCode(button, down)});
}

bool Mouse::platformMove(int dx, int dy)
{
    if (!wayland())
    {
#if defined(PHONEBOX_HAS_XTEST)
        if (Display *x = display())
        {
            XTestFakeRelativeMotionEvent(x, dx, dy, CurrentTime);
            XFlush(x);

            return true;
        }
#endif

        return tool(QStringLiteral("xdotool"), {QStringLiteral("mousemove_relative"), QStringLiteral("--"), QString::number(dx), QString::number(dy)});
    }

    return tool(QStringLiteral("ydotool"), {QStringLiteral("mousemove"), QStringLiteral("-x"), QString::number(dx), QStringLiteral("-y"), QString::number(dy)});
}
