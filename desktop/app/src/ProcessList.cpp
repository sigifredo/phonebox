

// own
#include <ProcessList.hpp>
#include <ToolRunner.hpp>

// qt
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QSet>
#include <QThread>

// system
#if defined(Q_OS_UNIX)
#include <csignal>
#include <unistd.h>
#endif

namespace
{
    constexpr int MaxInstances = 50;

    QString readText(const QString &path)
    {
        QFile file(path);

        if (!file.open(QIODevice::ReadOnly))
            return {};

        return QString::fromUtf8(file.readAll());
    }

    QString lowerName(const QString &name) { return name.toLower(); }

    /// @brief Un nombre más legible: sin la extensión.
    QString titleOf(const QString &name) { return name.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive) ? name.chopped(4) : name; }

    const QSet<QString> &protectedNames()
    {
        static const QSet<QString> names = [] {
            QSet<QString> set;

            for (const char *name : {"systemd", "init", "kthreadd", "xorg", "xwayland", "gnome-shell", "gnome-session-binary", "plasmashell", "kwin_x11", "kwin_wayland", "mutter", "pipewire", "pipewire-pulse", "wireplumber", "pulseaudio", "dbus-daemon", "dbus-broker", "sshd", "login", "gdm", "sddm", "lightdm", "networkmanager", "polkitd", "udisksd", "upowerd", "kernel_task", "launchd", "windowserver", "loginwindow", "dock", "finder", "systemuiserver", "coreaudiod", "mds", "mds_stores", "cfprefsd", "distnoted", "controlcenter", "notificationcenter", "phoneboxagent", "phonebox-server", "adb"})
                set.insert(QString::fromLatin1(name));

            return set;
        }();

        return names;
    }

    QList<ProcessList::Process> scanProc()
    {
        QList<ProcessList::Process> out;
        const long pageSize =
#if defined(Q_OS_UNIX)
            sysconf(_SC_PAGESIZE);
#else
            4096;
#endif

        for (const QString &entry : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        {
            bool ok = false;
            const int pid = entry.toInt(&ok);

            if (!ok)
                continue;

            const QString stat = readText(QStringLiteral("/proc/%1/stat").arg(pid));
            const int close = stat.lastIndexOf(QLatin1Char(')'));

            if (close < 0)
                continue;

            // Tras el nombre: estado, ppid, ... utime (14), stime (15) ... (contando desde 1 la pid).
            const QStringList fields = stat.mid(close + 2).split(QLatin1Char(' '));

            if (fields.size() < 22)
                continue;

            ProcessList::Process process;

            process.pid = pid;
            process.ppid = fields[1].toInt();
            process.ticks = fields[11].toULongLong() + fields[12].toULongLong();
            process.name = readText(QStringLiteral("/proc/%1/comm").arg(pid)).trimmed();

            // Los hilos del núcleo no tienen línea de comandos: no se listan.
            QString args = readText(QStringLiteral("/proc/%1/cmdline").arg(pid));

            if (args.isEmpty() || process.name.isEmpty())
                continue;

            args.replace(QChar(0), QLatin1Char(' '));
            process.args = args.trimmed().left(200);
            // Residente menos compartido: sumar la memoria compartida de 60 procesos del mismo programa la contaría 60 veces.
            const QStringList statm = readText(QStringLiteral("/proc/%1/statm").arg(pid)).split(QLatin1Char(' '));

            process.memMb = qMax(0.0, statm.value(1).toDouble() - statm.value(2).toDouble()) * static_cast<double>(pageSize) / 1048576.0;
            out.append(process);
        }

        return out;
    }

#if defined(Q_OS_MACOS)
    QList<ProcessList::Process> scanPs()
    {
        QList<ProcessList::Process> out;
        QByteArray bytes;

        if (!ToolRunner::run(QStringLiteral("ps"), {QStringLiteral("-axww"), QStringLiteral("-o"), QStringLiteral("pid=,ppid=,pcpu=,rss=,comm=")}, &bytes, 3000))
            return out;

        for (const QString &line : QString::fromUtf8(bytes).split(QLatin1Char('\n')))
        {
            const QStringList parts = line.simplified().split(QLatin1Char(' '));

            if (parts.size() < 5)
                continue;

            ProcessList::Process process;

            process.pid = parts[0].toInt();
            process.ppid = parts[1].toInt();
            process.cpuPercent = parts[2].toDouble();
            process.memMb = parts[3].toDouble() / 1024.0;
            process.args = parts.mid(4).join(QLatin1Char(' '));
            process.name = process.args.section(QLatin1Char('/'), -1);
            out.append(process);
        }

        return out;
    }
#endif

    QJsonObject groupJson(const QString &name, int count, double cpu, double mem)
    {
        return QJsonObject{{"name", name}, {"title", titleOf(name)}, {"count", count}, {"cpu", qRound(cpu * 10) / 10.0}, {"memMb", qRound(mem * 10) / 10.0}, {"locked", ProcessList::isProtected(name)}, {"hasIcon", false}};
    }
} // namespace

QJsonObject ProcessList::detail(const QString &name)
{
    sample();

    QJsonArray instances;

    for (const Process &process : last_)
    {
        if (lowerName(process.name) != lowerName(name) || instances.size() >= MaxInstances)
            continue;

        instances.append(QJsonObject{{"pid", process.pid}, {"cpu", qRound(qMax(0.0, process.cpuPercent) * 10) / 10.0}, {"memMb", qRound(process.memMb * 10) / 10.0}, {"startedAt", static_cast<double>(process.startedAt)}, {"args", process.args}, {"locked", isProtected(process.name)}});
    }

    return QJsonObject{{"name", name}, {"title", titleOf(name)}, {"locked", isProtected(name)}, {"instances", instances}};
}

bool ProcessList::isProtected(const QString &name) { return protectedNames().contains(lowerName(name)); }

ProcessList::KillResult ProcessList::killName(const QString &name)
{
    KillResult result;

    if (name.trimmed().isEmpty() || isProtected(name))
    {
        result.error = QStringLiteral("That process is protected");

        return result;
    }

    sample();

    for (const Process &process : last_)
    {
        if (lowerName(process.name) != lowerName(name))
            continue;

        const KillResult one = killPid(process.pid);

        result.killed += one.killed;
        result.failed += one.failed;
    }

    if (result.killed == 0 && result.error.isEmpty())
        result.error = QStringLiteral("No process was ended");

    return result;
}

ProcessList::KillResult ProcessList::killPid(int pid)
{
    KillResult result;

#if defined(Q_OS_UNIX)
    sample();

    // El proceso y todo lo que cuelga de él.
    QSet<int> tree{pid};
    bool grew = true;

    while (grew)
    {
        grew = false;

        for (const Process &process : last_)
            if (tree.contains(process.ppid) && !tree.contains(process.pid))
            {
                tree.insert(process.pid);
                grew = true;
            }
    }

    for (const Process &process : last_)
        if (process.pid == pid && isProtected(process.name))
        {
            result.error = QStringLiteral("That process is protected");

            return result;
        }

    if (pid == static_cast<int>(QCoreApplication::applicationPid()) || pid <= 1)
    {
        result.error = QStringLiteral("That process is protected");

        return result;
    }

    for (int victim : tree)
    {
        bool protectedChild = false;

        for (const Process &process : last_)
            if (process.pid == victim)
                protectedChild = isProtected(process.name);

        if (protectedChild)
            continue;

        if (::kill(victim, SIGTERM) == 0)
            ++result.killed;
        else
            ++result.failed;
    }

    if (result.killed == 0)
        result.error = QStringLiteral("No process was ended");
#else
    Q_UNUSED(pid)
    result.error = QStringLiteral("Ending processes is not supported on this system yet");
#endif

    return result;
}

QJsonObject ProcessList::list(int top)
{
    sample();

    struct Group
    {
        int count = 0;
        double cpu = 0;
        double mem = 0;
        QString name;
    };

    QHash<QString, Group> groups;

    for (const Process &process : last_)
    {
        Group &group = groups[lowerName(process.name)];

        group.name = process.name;
        ++group.count;
        group.cpu += qMax(0.0, process.cpuPercent);
        group.mem += process.memMb;
    }

    QList<Group> all = groups.values();

    std::sort(all.begin(), all.end(), [](const Group &a, const Group &b) { return a.cpu != b.cpu ? a.cpu > b.cpu : a.mem > b.mem; });

    // Los que más CPU usan y, además, los que más memoria.
    QList<Group> chosen = all.mid(0, top);
    QList<Group> byMemory = all;

    std::sort(byMemory.begin(), byMemory.end(), [](const Group &a, const Group &b) { return a.mem > b.mem; });

    for (const Group &group : byMemory.mid(0, qMin(top, 50)))
    {
        bool present = false;

        for (const Group &other : chosen)
            present = present || other.name == group.name;

        if (!present)
            chosen.append(group);
    }

    QJsonArray array;
    int total = 0;

    for (const Group &group : all)
        total += group.count;

    for (const Group &group : chosen)
        array.append(groupJson(group.name, group.count, group.cpu, group.mem));

    return QJsonObject{{"total", total}, {"groupCount", static_cast<int>(all.size())}, {"groups", array}};
}

QList<ProcessList::Process> ProcessList::scan()
{
#if defined(Q_OS_LINUX)
    return scanProc();
#elif defined(Q_OS_MACOS)
    return scanPs();
#else
    return {};
#endif
}

void ProcessList::sample()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    // Dos peticiones seguidas comparten la lectura: la CPU necesita tiempo entre muestras para tener sentido.
    if (!last_.isEmpty() && now - previousAt_ < 700)
        return;

#if defined(Q_OS_LINUX)
    QList<Process> processes = scanProc();
    const double seconds = previousAt_ > 0 ? (now - previousAt_) / 1000.0 : 0;
    const long clock = sysconf(_SC_CLK_TCK);
    const int cores = qMax(1, QThread::idealThreadCount());

    for (Process &process : processes)
    {
        if (seconds > 0 && previousTicks_.contains(process.pid))
            process.cpuPercent = qMax<double>(0, static_cast<double>(process.ticks - previousTicks_.value(process.pid))) / (static_cast<double>(clock) * seconds * cores) * 100.0;
        else
            process.cpuPercent = 0;
    }

    previousTicks_.clear();

    for (const Process &process : processes)
        previousTicks_.insert(process.pid, process.ticks);

    last_ = processes;
#else
    last_ = scan();
#endif

    previousAt_ = now;
}
