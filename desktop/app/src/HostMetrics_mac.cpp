

// own
#include <HostMetrics.hpp>

// system
#include <ifaddrs.h>
#include <mach/mach.h>
#include <net/if.h>
#include <net/if_var.h>
#include <sys/sysctl.h>
#include <sys/time.h>

namespace
{
    template <typename T>
    bool sysctlValue(const char *name, T &value)
    {
        size_t size = sizeof(T);

        return sysctlbyname(name, &value, &size, nullptr, 0) == 0;
    }
} // namespace

HostMetrics::CpuTimes HostMetrics::cpuTimes()
{
    host_cpu_load_info_data_t load;
    mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;

    if (host_statistics(mach_host_self(), HOST_CPU_LOAD_INFO, reinterpret_cast<host_info_t>(&load), &count) != KERN_SUCCESS)
        return {};

    CpuTimes times;

    for (int i = 0; i < CPU_STATE_MAX; ++i)
        times.total += load.cpu_ticks[i];

    times.idle = load.cpu_ticks[CPU_STATE_IDLE];

    return times;
}

QString HostMetrics::cpuName()
{
    char buffer[256] = {};
    size_t size = sizeof(buffer);

    if (sysctlbyname("machdep.cpu.brand_string", buffer, &size, nullptr, 0) != 0)
        return {};

    return QString::fromUtf8(buffer).trimmed();
}

double HostMetrics::cpuTemperature() { return -1; }

HostMetrics::Memory HostMetrics::memory()
{
    quint64 total = 0;

    if (!sysctlValue("hw.memsize", total))
        return {};

    vm_statistics64_data_t vm;
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;

    if (host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &count) != KERN_SUCCESS)
        return {0, total};

    vm_size_t page = 0;

    host_page_size(mach_host_self(), &page);

    // Lo que usan los programas: activa, cableada y comprimida; la caché y la inactiva se devuelven.
    const quint64 used = (static_cast<quint64>(vm.active_count) + vm.wire_count + vm.compressor_page_count) * page;

    return {used, total};
}

HostMetrics::NetBytes HostMetrics::netBytes()
{
    NetBytes bytes;
    ifaddrs *list = nullptr;

    if (getifaddrs(&list) != 0)
        return bytes;

    for (ifaddrs *entry = list; entry != nullptr; entry = entry->ifa_next)
    {
        if (entry->ifa_addr == nullptr || entry->ifa_addr->sa_family != AF_LINK || (entry->ifa_flags & IFF_LOOPBACK) != 0 || (entry->ifa_flags & IFF_UP) == 0)
            continue;

        const auto *data = static_cast<const if_data *>(entry->ifa_data);

        if (data == nullptr)
            continue;

        bytes.received += data->ifi_ibytes;
        bytes.sent += data->ifi_obytes;
    }

    freeifaddrs(list);

    return bytes;
}

HostMetrics::Memory HostMetrics::swap()
{
    xsw_usage usage;
    size_t size = sizeof(usage);

    if (sysctlbyname("vm.swapusage", &usage, &size, nullptr, 0) != 0)
        return {};

    return {usage.xsu_used, usage.xsu_total};
}

qint64 HostMetrics::uptimeSeconds()
{
    timeval boot;
    size_t size = sizeof(boot);
    int mib[2] = {CTL_KERN, KERN_BOOTTIME};

    if (sysctl(mib, 2, &boot, &size, nullptr, 0) != 0)
        return 0;

    return static_cast<qint64>(time(nullptr) - boot.tv_sec);
}
