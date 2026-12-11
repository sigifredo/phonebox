

#ifndef AUDIOEQUALIZER_HPP
#define AUDIOEQUALIZER_HPP

// qt
#include <QJsonObject>
#include <QList>
#include <QString>

/**
 * @brief El ecualizador de diez bandas del widget Ecualizador (solo Linux): una cadena de filtros de PipeWire que se interpone como salida por defecto.
 *
 * La cadena es un proceso `pipewire -c equalizer.conf` que este agente arranca y que sigue vivo si el agente se cierra; al volver se reconoce por su línea de comandos
 * y su hora de inicio. La salida real a la que apunta se guarda para devolver el sonido allí al apagarlo. En otros sistemas dice que no está disponible.
 */
class AudioEqualizer
{
public:
    static constexpr int Bands = 10;
    static constexpr double Limit = 12;
    static constexpr double Step = 0.5;

    /// @brief La configuración de PipeWire de la cadena de filtros con @p gains, hacia la salida @p target (vacía si no se conoce).
    static QString buildConfig(const QList<double> &gains, const QString &target);

    /// @brief @p gain acotada a ±12 dB y redondeada a pasos de 0,5; 0 si no es un número.
    static double clamp(double gain);

    /// @brief true si @p cmdline (con sus argumentos separados por NUL) es un `pipewire -c <configPath>`.
    static bool commandLineIsOurs(const QByteArray &cmdline, const QString &configPath);

    /// @brief Apaga el ecualizador y devuelve el sonido a la salida de antes. false si no se pudo.
    bool disable();

    /// @brief Enciende el ecualizador (arranca la cadena si hace falta) y lo fija como salida por defecto.
    bool enable();

    /// @brief Las frecuencias centrales de las bandas, en Hz.
    static const QList<int> &freqs();

    /// @brief El único ecualizador del agente, con su estado en `<localDir>/equalizer.json`.
    static AudioEqualizer &instance();

    /// @brief Lo que el teléfono ve: `{available, enabled, error, freqs, gains, limit}`.
    QJsonObject json();

    /// @brief El id del nodo `phonebox_eq_sink` en la salida de `pw-dump`, o -1 si no está.
    static int nodeIdIn(const QByteArray &pwDump);

    /// @brief Los parámetros de `pw-cli s <nodo> Props` que ponen @p gains en las dos vías.
    static QString paramsFor(const QList<double> &gains);

    /// @brief Pone todas las bandas a 0 dB.
    bool reset();

    /// @brief Vuelve a poner la cadena tras reiniciar el agente o el servidor de sonido, si estaba encendido.
    void restoreIfWanted();

    /// @brief Fija la ganancia de la banda @p band a @p gain dB.
    bool setBand(int band, double gain);

    /// @brief La hora de inicio (en ticks) que dice el contenido de `/proc/<pid>/stat`, o -1.
    static qint64 startTicksIn(const QByteArray &stat);

    /// @brief true si están `pipewire`, `pw-cli`, `pw-dump` y `pactl`.
    static bool supported();

private:
    qint64 checkedAt_ = 0;
    bool enabled_ = false;
    QList<double> gains_;
    int nodeId_ = -1;
    qint64 pid_ = 0;
    qint64 pidStart_ = -1;
    QString previousOutput_;
    bool wanted_ = false;

    AudioEqualizer();

    bool applyGains();
    bool findNode();
    void load();
    void persist() const;
    bool startChain();
    void stop(qint64 pid, qint64 start);
};

#endif
