

// own
#include <ConfigStore.hpp>
#include <SpectrumAnalyzer.hpp>

// qt
#include <QDateTime>
#include <QStandardPaths>
#include <QtGlobal>

// std
#include <cmath>
#include <complex>

#define CLASS_NAME "SpectrumAnalyzer"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"

namespace
{
    constexpr double FloorDb = -66.0;
    constexpr double MaxHz = 16000.0;
    constexpr double MinHz = 40.0;
    // La música cae hacia los agudos: se sube para que las barras se vean parejas.
    constexpr double SlopeDbPerOctave = 3.0;
    constexpr double TopDb = -6.0;

    qint64 now() { return QDateTime::currentMSecsSinceEpoch(); }

    const QVector<double> &hann()
    {
        static const QVector<double> window = [] {
            QVector<double> w(SpectrumAnalyzer::FftSize);

            for (int i = 0; i < SpectrumAnalyzer::FftSize; ++i)
                w[i] = 0.5 * (1 - std::cos(2 * M_PI * i / (SpectrumAnalyzer::FftSize - 1)));

            return w;
        }();

        return window;
    }

    /// @brief La FFT de @p data en su sitio (la longitud es potencia de dos).
    void fft(std::vector<std::complex<double>> &data)
    {
        const size_t n = data.size();

        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;

            for (; (j & bit) != 0; bit >>= 1)
                j ^= bit;

            j ^= bit;

            if (i < j)
                std::swap(data[i], data[j]);
        }

        for (size_t len = 2; len <= n; len <<= 1)
        {
            const double angle = -2 * M_PI / static_cast<double>(len);
            const std::complex<double> step(std::cos(angle), std::sin(angle));

            for (size_t i = 0; i < n; i += len)
            {
                std::complex<double> w(1, 0);

                for (size_t k = 0; k < len / 2; ++k)
                {
                    const std::complex<double> u = data[i + k];
                    const std::complex<double> v = data[i + k + len / 2] * w;

                    data[i + k] = u + v;
                    data[i + k + len / 2] = u - v;
                    w *= step;
                }
            }
        }
    }
} // namespace

SpectrumAnalyzer::SpectrumAnalyzer(const ConfigStore &config, QObject *parent)
    : QObject(parent)
    , config_(config)
    , ring_(FftSize, 0.0f)
{
    timer_.setInterval(1000 / Fps);

    connect(&process_, &QProcess::readyReadStandardOutput, this, &SpectrumAnalyzer::onReadyRead);
    connect(&timer_, &QTimer::timeout, this, &SpectrumAnalyzer::tick);
}

SpectrumAnalyzer::~SpectrumAnalyzer() { stop(); }

bool SpectrumAnalyzer::active() const { return now() < keepUntil_ && process_.state() != QProcess::NotRunning; }

QList<int> SpectrumAnalyzer::analyze(const QVector<float> &samples, int sampleRate)
{
    QList<int> bands(Bands, 0);

    if (samples.size() != FftSize)
        return bands;

    std::vector<std::complex<double>> data(FftSize);

    for (int i = 0; i < FftSize; ++i)
        data[i] = std::isfinite(samples[i]) ? samples[i] * hann()[i] : 0.0;

    fft(data);

    const double binHz = static_cast<double>(sampleRate) / FftSize;
    const double top = qMin(MaxHz, sampleRate / 2.0 * 0.95);

    for (int b = 0; b < Bands; ++b)
    {
        const double lo = MinHz * std::pow(top / MinHz, static_cast<double>(b) / Bands);
        const double hi = MinHz * std::pow(top / MinHz, static_cast<double>(b + 1) / Bands);
        const int i0 = qMax(1, static_cast<int>(std::floor(lo / binHz)));
        const int i1 = qMax(i0, qMin(FftSize / 2 - 1, static_cast<int>(std::ceil(hi / binHz)) - 1));
        double peak = 0;

        for (int i = i0; i <= i1; ++i)
            peak = qMax(peak, std::abs(data[i]));

        // Amplitud de una senoidal en la banda: |X| * 2 / suma(ventana), y la suma de Hann es N / 2.
        const double amplitude = peak * 4 / FftSize;
        const double db = 20 * std::log10(amplitude + 1e-9) + SlopeDbPerOctave * std::log2(std::sqrt(lo * hi) / 1000);

        bands[b] = static_cast<int>(std::lround(qBound(0.0, (db - FloorDb) / (TopDb - FloorDb), 1.0) * 100));
    }

    return bands;
}

QList<int> SpectrumAnalyzer::frame() const { return frame_; }

bool SpectrumAnalyzer::shown() const { return !config_.widgets(QStringLiteral("spectrum")).isEmpty(); }

bool SpectrumAnalyzer::want()
{
    if (!shown())
        return false;

    keepUntil_ = now() + KeepMs;
    start();

    return true;
}

void SpectrumAnalyzer::start()
{
    if (process_.state() != QProcess::NotRunning)
        return;

#if defined(Q_OS_LINUX)
    if (QStandardPaths::findExecutable(QStringLiteral("parec")).isEmpty())
        return;

    // El monitor de la salida por defecto, en mono y en coma flotante: solo se miran los niveles.
    process_.start(QStringLiteral("parec"), {QStringLiteral("--device=@DEFAULT_MONITOR@"), QStringLiteral("--format=float32le"), QStringLiteral("--rate=%1").arg(SampleRate), QStringLiteral("--channels=1"), QStringLiteral("--latency-msec=20")});
    timer_.start();
#endif
}

void SpectrumAnalyzer::stop()
{
    timer_.stop();

    if (process_.state() != QProcess::NotRunning)
    {
        process_.terminate();

        if (!process_.waitForFinished(500))
            process_.kill();
    }

    frame_.clear();
    rest_.clear();
}

void SpectrumAnalyzer::onReadyRead()
{
    // Un trozo puede cortar un número a medias: lo que sobra espera al siguiente.
    const QByteArray data = rest_ + process_.readAllStandardOutput();
    const int count = static_cast<int>(data.size() / static_cast<qsizetype>(sizeof(float)));
    const float *samples = reinterpret_cast<const float *>(data.constData());

    for (int i = 0; i < count; ++i)
    {
        ring_[ringPos_] = samples[i];
        ringPos_ = (ringPos_ + 1) % FftSize;
    }

    rest_ = data.mid(static_cast<qsizetype>(count) * static_cast<qsizetype>(sizeof(float)));
}

void SpectrumAnalyzer::tick()
{
    if (now() >= keepUntil_)
    {
        PHONEBOX_INFO() << "captura detenida: nadie la pide";
        stop();

        return;
    }

    // Las últimas FftSize muestras, en orden: el anillo empieza donde se escribe a continuación.
    QVector<float> window(FftSize);

    for (int i = 0; i < FftSize; ++i)
        window[i] = ring_[(ringPos_ + i) % FftSize];

    frame_ = analyze(window, SampleRate);

    emit frameReady(frame_);
}
