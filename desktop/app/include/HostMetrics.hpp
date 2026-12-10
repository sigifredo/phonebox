

#ifndef HOSTMETRICS_HPP
#define HOSTMETRICS_HPP

// qt
#include <QString>
#include <QtGlobal>

/**
 * @brief Lecturas crudas del sistema operativo: una implementación por plataforma (`HostMetrics_linux.cpp`, `_win.cpp`, `_mac.cpp`).
 *
 * Todo devuelve valores acumulados o instantáneos sin calcular nada; `SystemMonitor` saca de ahí los porcentajes y las tasas.
 */
class HostMetrics
{
public:
    /// @brief Tiempos acumulados de la CPU en las mismas unidades: @p idle (ocioso) y @p total (todo).
    struct CpuTimes
    {
        quint64 idle = 0;
        quint64 total = 0;
    };

    /// @brief Bytes acumulados que entraron y salieron por las interfaces reales (sin bucle local ni virtuales).
    struct NetBytes
    {
        quint64 received = 0;
        quint64 sent = 0;
    };

    /// @brief Memoria en bytes: @p used es lo que usan los programas, sin la caché que el sistema puede devolver.
    struct Memory
    {
        quint64 used = 0;
        quint64 total = 0;
    };

    HostMetrics() = delete;

    static CpuTimes cpuTimes();

    /// @brief Modelo del procesador, o vacío.
    static QString cpuName();

    /// @brief Temperatura del procesador en °C, o un número negativo si el sistema no la da.
    static double cpuTemperature();

    static Memory memory();

    static NetBytes netBytes();

    static Memory swap();

    /// @brief Segundos desde que arrancó el equipo.
    static qint64 uptimeSeconds();
};

#endif
