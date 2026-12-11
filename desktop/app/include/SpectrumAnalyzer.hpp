

#ifndef SPECTRUMANALYZER_HPP
#define SPECTRUMANALYZER_HPP

// qt
#include <QByteArray>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVector>

class ConfigStore;

/**
 * @brief El analizador de espectro del widget «Barras de espectro»: 48 bandas (0 a 100) del sonido que reproduce el equipo, a 30 por segundo.
 *
 * Solo captura mientras un widget lo pide y hasta 5 s después de la última petición; del equipo no sale audio, solo los niveles de las bandas. En Linux captura
 * el monitor de la salida con `parec`.
 */
class SpectrumAnalyzer : public QObject
{
    Q_OBJECT

public:
    explicit SpectrumAnalyzer(const ConfigStore &config, QObject *parent = nullptr);

    ~SpectrumAnalyzer() override;

    static constexpr int Bands = 48;
    static constexpr int FftSize = 2048;
    static constexpr int Fps = 30;
    static constexpr int KeepMs = 5000;
    static constexpr int SampleRate = 44100;

    /// @brief true mientras alguien lo pidió hace poco y la captura corre.
    bool active() const;

    /// @brief Las bandas de @p samples (exactamente `FftSize` muestras de -1 a 1 a @p sampleRate Hz), cada una de 0 a 100.
    static QList<int> analyze(const QVector<float> &samples, int sampleRate);

    /// @brief La última lectura, o vacío si todavía no hay.
    QList<int> frame() const;

    /// @brief true si una página activa tiene un widget `spectrum`.
    bool shown() const;

    /// @brief Un widget lo pide: mantiene la captura viva unos segundos y la arranca si no corre. false si no hay widget.
    bool want();

signals:
    /// @brief Hay una lectura nueva (30 por segundo mientras está activo).
    void frameReady(const QList<int> &bands);

private:
    const ConfigStore &config_;
    QList<int> frame_;
    qint64 keepUntil_ = 0;
    QProcess process_;
    QByteArray rest_;
    QVector<float> ring_;
    int ringPos_ = 0;
    QTimer timer_;

    void start();
    void stop();

private slots:
    void onReadyRead();
    void tick();
};

#endif
