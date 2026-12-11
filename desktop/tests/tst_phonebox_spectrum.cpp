

// own
#include <SpectrumAnalyzer.hpp>

// qt
#include <QTest>

// std
#include <cmath>

class TstPhoneboxSpectrum : public QObject
{
    Q_OBJECT

private:
    static QVector<float> sine(double hz, double amplitude)
    {
        QVector<float> samples(SpectrumAnalyzer::FftSize);

        for (int i = 0; i < samples.size(); ++i)
            samples[i] = static_cast<float>(amplitude * std::sin(2 * M_PI * hz * i / SpectrumAnalyzer::SampleRate));

        return samples;
    }

private slots:
    void aLouderToneIsTaller()
    {
        const QList<int> quiet = SpectrumAnalyzer::analyze(sine(1000, 0.01), SpectrumAnalyzer::SampleRate);
        const QList<int> loud = SpectrumAnalyzer::analyze(sine(1000, 0.5), SpectrumAnalyzer::SampleRate);

        QVERIFY(*std::max_element(loud.begin(), loud.end()) > *std::max_element(quiet.begin(), quiet.end()));
    }

    void aToneLightsItsOwnBand()
    {
        const QList<int> low = SpectrumAnalyzer::analyze(sine(100, 0.5), SpectrumAnalyzer::SampleRate);
        const QList<int> high = SpectrumAnalyzer::analyze(sine(8000, 0.5), SpectrumAnalyzer::SampleRate);
        const int lowPeak = static_cast<int>(std::max_element(low.begin(), low.end()) - low.begin());
        const int highPeak = static_cast<int>(std::max_element(high.begin(), high.end()) - high.begin());

        QVERIFY(low[lowPeak] > 60);
        QVERIFY(high[highPeak] > 60);
        QVERIFY(lowPeak < highPeak);
        QVERIFY(highPeak > 30);
    }

    void silenceIsFlat()
    {
        const QList<int> bands = SpectrumAnalyzer::analyze(QVector<float>(SpectrumAnalyzer::FftSize, 0.0f), SpectrumAnalyzer::SampleRate);

        QCOMPARE(bands.size(), int(SpectrumAnalyzer::Bands));
        QCOMPARE(*std::max_element(bands.begin(), bands.end()), 0);
    }

    void wrongSizeGivesNothing()
    {
        const QList<int> bands = SpectrumAnalyzer::analyze(QVector<float>(10), 44100);

        QCOMPARE(*std::max_element(bands.begin(), bands.end()), 0);
    }
};

QTEST_MAIN(TstPhoneboxSpectrum)

#include "tst_phonebox_spectrum.moc"
