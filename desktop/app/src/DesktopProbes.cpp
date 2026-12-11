

// own
#include <DesktopProbes.hpp>
#include <ProcessList.hpp>
#include <ToolRunner.hpp>

// qt
#include <QDateTime>

QString DesktopProbes::frontApp()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    // Medido tras la lectura anterior: `xdotool` puede tardar y todas las reglas de la vuelta reutilizan la respuesta.
    if (frontAt_ != 0 && now - frontAt_ < 1500)
        return front_;

    front_.clear();

#if defined(Q_OS_LINUX)
    if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
    {
        QByteArray out;

        if (ToolRunner::run(QStringLiteral("xdotool"), {QStringLiteral("getactivewindow"), QStringLiteral("getwindowclassname")}, &out))
            front_ = QString::fromUtf8(out).trimmed();
    }
#elif defined(Q_OS_MACOS)
    QByteArray out;

    if (ToolRunner::run(QStringLiteral("osascript"), {QStringLiteral("-e"), QStringLiteral("tell application \"System Events\" to get name of first process whose frontmost is true")}, &out))
        front_ = QString::fromUtf8(out).trimmed();
#endif

    frontAt_ = QDateTime::currentMSecsSinceEpoch();

    return front_;
}

double DesktopProbes::idleSeconds()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (idleAt_ != 0 && now - idleAt_ < 5000)
        return idle_;

    idleAt_ = now;
    idle_ = 0;

#if defined(Q_OS_LINUX)
    QByteArray out;

    if (ToolRunner::run(QStringLiteral("xprintidle"), {}, &out))
        idle_ = parseIdle(QString::fromUtf8(out));
#endif

    return idle_;
}

double DesktopProbes::parseIdle(const QString &output)
{
    bool ok = false;
    const double ms = output.trimmed().toDouble(&ok);

    return ok && ms > 0 ? ms / 1000.0 : 0;
}

QStringList DesktopProbes::processNames()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (processesAt_ != 0 && now - processesAt_ < 3000)
        return processes_;

    processes_.clear();

    for (const ProcessList::Process &process : ProcessList::scan())
        processes_.append(process.name);

    processes_.removeDuplicates();
    processesAt_ = now;

    return processes_;
}
