

#ifndef GPUMONITOR_HPP
#define GPUMONITOR_HPP

// qt
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>

/**
 * @brief Las tarjetas gráficas del equipo (solo Linux): NVIDIA por `nvidia-smi` y AMD o Intel por sysfs.
 *
 * `nvidia-smi` se lanza solo mientras una página muestra un widget que lee la GPU, y se para al dejar de mostrarse. Si el núcleo suspendió la tarjeta (portátiles) no se
 * le pregunta, para no despertarla. Unidades: carga y ventilador en %, temperaturas en °C, potencia en W, memoria en GB, relojes en MHz.
 */
class GpuMonitor : public QObject
{
    Q_OBJECT

public:
    /// @brief Una tarjeta. Los campos que no se pudieron leer quedan vacíos (NaN).
    struct Gpu
    {
        QString driver;
        double fan = qQNaN();
        double fanRpm = qQNaN();
        double clock = qQNaN();
        double hotSpot = qQNaN();
        bool integrated = false;
        double memClock = qQNaN();
        double memTemp = qQNaN();
        QString name;
        double power = qQNaN();
        double powerLimit = qQNaN();
        double sharedTotal = qQNaN();
        double sharedUsed = qQNaN();
        QString source;
        double temp = qQNaN();
        double tempMax = qQNaN();
        double util = qQNaN();
        QString vendor;
        double vramTotal = qQNaN();
        double vramUsed = qQNaN();
    };

    explicit GpuMonitor(QObject *parent = nullptr);

    ~GpuMonitor() override;

    /// @brief Las tarjetas como las ve el teléfono: `[{name, util, temp, power, powerLimit, vramUsed, vramTotal, fan, clock, vendor, source, integrated, ...}]`.
    QJsonArray json() const;

    /// @brief Las tarjetas de nvidia-smi de @p line (una línea de `--query-gpu=index,utilization.gpu,temperature.gpu,power.draw,power.limit,memory.used,memory.total,fan.speed,clocks.gr,clocks.mem`).
    static bool parseNvidiaLine(const QString &line, const QHash<int, QPair<QString, QString>> &names, int &index, Gpu &gpu);

    /// @brief `índice → (nombre, controlador)` de la salida de `nvidia-smi --query-gpu=index,name,driver_version`.
    static QHash<int, QPair<QString, QString>> parseNvidiaNames(const QString &text);

    /// @brief Las tarjetas AMD e Intel que muestra sysfs bajo @p drmRoot.
    static QList<Gpu> readSysfs(const QString &drmRoot = QStringLiteral("/sys/class/drm"));

    /// @brief Mira el estado: arranca o para nvidia-smi según @p config y relee sysfs. Se llama una vez por segundo.
    void update(const QJsonObject &config);

    /// @brief true si algún widget de una página activa lee la GPU (el de detalles, o una métrica, un indicador o un gráfico con una serie de GPU).
    static bool widgetShown(const QJsonObject &config);

private:
    qint64 lastNvidiaAt_ = 0;
    QHash<int, Gpu> nvidia_;
    QHash<int, QPair<QString, QString>> nvidiaNames_;
    QProcess *nvidiaProcess_ = nullptr;
    qint64 retryAt_ = 0;
    QList<Gpu> sysfs_;

    void startNvidia();
    void stopNvidia();
    static QJsonObject toJson(const Gpu &gpu);
};

#endif
