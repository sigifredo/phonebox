

#ifndef PROCESSLIST_HPP
#define PROCESSLIST_HPP

// qt
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

/**
 * @brief Los procesos del equipo agrupados por nombre, con su uso de CPU y memoria, y la forma de terminarlos.
 *
 * El porcentaje de CPU sale de comparar dos lecturas, así que la primera lista lo trae en 0. Los procesos del sistema y los del propio
 * agente están bloqueados: no se pueden terminar desde el teléfono. En Windows todavía no hay implementación.
 */
class ProcessList
{
public:
    /// @brief Un proceso tal como lo da el sistema.
    struct Process
    {
        QString args;
        double cpuPercent = -1;
        double memMb = 0;
        QString name;
        int pid = 0;
        int ppid = 0;
        qint64 startedAt = 0;
        quint64 ticks = 0;
    };

    /// @brief Qué pasó al terminar procesos.
    struct KillResult
    {
        QString error;
        int failed = 0;
        int killed = 0;
    };

    /// @brief Las instancias de @p name.
    QJsonObject detail(const QString &name);

    /// @brief Si @p name es un proceso que el teléfono no puede terminar.
    static bool isProtected(const QString &name);

    KillResult killName(const QString &name);

    /// @brief Termina el proceso @p pid y sus hijos.
    KillResult killPid(int pid);

    /// @brief `{name, title, count, cpu, memMb, locked, hasIcon}`: los @p top grupos con más CPU y con más memoria.
    QJsonObject list(int top);

    /// @brief Los procesos del sistema ahora.
    static QList<Process> scan();

private:
    QList<Process> last_;
    qint64 previousAt_ = 0;
    QHash<int, quint64> previousTicks_;

    void sample();
};

#endif
