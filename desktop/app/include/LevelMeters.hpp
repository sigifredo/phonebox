

#ifndef LEVELMETERS_HPP
#define LEVELMETERS_HPP

// qt
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>

/**
 * @brief Los medidores de nivel del mezclador (solo Linux): el pico reciente de cada salida, entrada y aplicación.
 *
 * Cada medidor es un `parec` que mide un dispositivo (su monitor, si es una salida) o un flujo de una aplicación. Solo corren si `controls.linuxLevels` está
 * encendido y una página muestra un widget con medidor, y se paran 5 s después de la última petición. Cada lectura devuelve el pico desde la anterior.
 */
class LevelMeters : public QObject
{
    Q_OBJECT

public:
    static constexpr int IdleMs = 5000;
    static constexpr int MaxMeters = 16;
    static constexpr int Rate = 8000;

    /// @brief true si los ajustes piden medidores (`controls.linuxLevels`) y una página activa tiene un widget que los muestra.
    static bool allowed(const QJsonObject &config);

    /// @brief El único medidor del agente.
    static LevelMeters &instance();

    /// @brief El pico (0 a 1) de las muestras float32 de @p data, junto con @p carry, que guarda los bytes de una muestra cortada al final.
    static double peakOf(const QByteArray &data, QByteArray &carry);

    /// @brief `{devices:[{id,peak}], sessions:[{id,peak}]}`: el pico de cada medidor desde la lectura anterior. Los medidores arrancan en la primera lectura.
    QJsonObject read(const QJsonObject &config);

private:
    struct Meter
    {
        QByteArray carry;
        QProcess *process = nullptr;
        double peak = 0;
    };

    qint64 lastRead_ = 0;
    QHash<QString, Meter> meters_;
    QTimer timer_;

    explicit LevelMeters(QObject *parent = nullptr);

    void ensure(const QString &key, const QStringList &arguments);
    void stopAll();
    void tick();
};

#endif
