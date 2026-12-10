

#ifndef SYSTEMMONITOR_HPP
#define SYSTEMMONITOR_HPP

// own
#include <HostMetrics.hpp>

// qt
#include <QJsonArray>
#include <QJsonObject>
#include <QMutex>
#include <QObject>
#include <QTimer>

/**
 * @brief Mide la CPU, la memoria, la red y los discos una vez por segundo y arma el bloque `pc` del estado del teléfono.
 *
 * Las lecturas del sistema las hace `HostMetrics`. Las GPU y los sensores que necesitan programas externos llegan en la etapa 4:
 * mientras tanto sus campos van vacíos, con la forma que espera el panel.
 */
class SystemMonitor : public QObject
{
    Q_OBJECT

public:
    explicit SystemMonitor(QObject *parent = nullptr);

    /// @brief La última muestra, con `seq` y `runId` para que el panel distinga una muestra nueva de la misma enviada otra vez.
    QJsonObject read() const;

    /// @brief Toma una muestra ahora (el temporizador lo hace cada segundo).
    void sample();

    /// @brief Empieza a medir.
    void start();

private:
    QString cpuName_;
    HostMetrics::CpuTimes cpuTimes_;
    QJsonArray disks_;
    mutable QMutex lock_;
    HostMetrics::NetBytes net_;
    qint64 netAt_ = 0;
    QString runId_;
    QJsonObject sample_;
    quint64 seq_ = 0;
    int ticks_ = 0;
    QTimer timer_;

    static QJsonArray readDisks();
};

#endif
