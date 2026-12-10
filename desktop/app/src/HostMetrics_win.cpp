

// own
#include <HostMetrics.hpp>

// qt
#include <QSettings>

// system
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>

namespace
{
    quint64 fileTime(const FILETIME &time) { return (static_cast<quint64>(time.dwHighDateTime) << 32) | time.dwLowDateTime; }
} // namespace

HostMetrics::CpuTimes HostMetrics::cpuTimes()
{
    FILETIME idle, kernel, user;

    if (!GetSystemTimes(&idle, &kernel, &user))
        return {};

    // El tiempo del núcleo ya incluye el ocioso.
    return {fileTime(idle), fileTime(kernel) + fileTime(user)};
}

QString HostMetrics::cpuName()
{
    return QSettings(QStringLiteral("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0"), QSettings::NativeFormat).value(QStringLiteral("ProcessorNameString")).toString().trimmed();
}

double HostMetrics::cpuTemperature() { return -1; }

HostMetrics::Memory HostMetrics::memory()
{
    MEMORYSTATUSEX status{};

    status.dwLength = sizeof(status);

    if (!GlobalMemoryStatusEx(&status))
        return {};

    return {status.ullTotalPhys - status.ullAvailPhys, status.ullTotalPhys};
}

HostMetrics::NetBytes HostMetrics::netBytes()
{
    NetBytes bytes;
    PMIB_IF_TABLE2 table = nullptr;

    if (GetIfTable2(&table) != NO_ERROR)
        return bytes;

    for (ULONG i = 0; i < table->NumEntries; ++i)
    {
        const MIB_IF_ROW2 &row = table->Table[i];

        if (row.OperStatus != IfOperStatusUp || row.Type == IF_TYPE_SOFTWARE_LOOPBACK || row.InterfaceAndOperStatusFlags.FilterInterface)
            continue;

        bytes.received += row.InOctets;
        bytes.sent += row.OutOctets;
    }

    FreeMibTable(table);

    return bytes;
}

HostMetrics::Memory HostMetrics::swap()
{
    MEMORYSTATUSEX status{};

    status.dwLength = sizeof(status);

    if (!GlobalMemoryStatusEx(&status) || status.ullTotalPageFile <= status.ullTotalPhys)
        return {};

    // El archivo de paginación incluye la memoria física: se resta.
    const quint64 total = status.ullTotalPageFile - status.ullTotalPhys;
    const quint64 free = status.ullAvailPageFile > status.ullAvailPhys ? status.ullAvailPageFile - status.ullAvailPhys : 0;

    return {total > free ? total - free : 0, total};
}

qint64 HostMetrics::uptimeSeconds() { return static_cast<qint64>(GetTickCount64() / 1000); }
