

// own
#include <LevelMeters.hpp>

// qt
#include <QJsonDocument>
#include <QTest>

class TstPhoneboxLevelMeters : public QObject
{
    Q_OBJECT

private slots:
    void peakIsTheLargestSample()
    {
        const float samples[] = {0.1f, -0.8f, 0.3f};
        QByteArray carry;

        QCOMPARE(LevelMeters::peakOf(QByteArray(reinterpret_cast<const char *>(samples), sizeof(samples)), carry), double(0.8f));
        QVERIFY(carry.isEmpty());
    }

    void aSampleCutInHalfIsKept()
    {
        const float samples[] = {0.25f, -0.5f};
        const QByteArray all(reinterpret_cast<const char *>(samples), sizeof(samples));
        QByteArray carry;

        QCOMPARE(LevelMeters::peakOf(all.left(6), carry), double(0.25f));
        QCOMPARE(carry.size(), 2);
        QCOMPARE(LevelMeters::peakOf(all.mid(6), carry), double(0.5f));
        QVERIFY(carry.isEmpty());
    }

    void peakIsClampedAndIgnoresNonNumbers()
    {
        const float samples[] = {3.0f, std::nanf("")};
        QByteArray carry;

        QCOMPARE(LevelMeters::peakOf(QByteArray(reinterpret_cast<const char *>(samples), sizeof(samples)), carry), 1.0);
    }

    void needsTheSwitchAndAMeterWidget()
    {
        const auto config = [](bool on, const QString &type) { return QJsonDocument::fromJson(QStringLiteral(R"({"controls":{"linuxLevels":%1},"pages":[{"enabled":true,"widgets":[{"type":"%2"}]}]})").arg(on ? "true" : "false", type).toUtf8()).object(); };

#if defined(Q_OS_LINUX)
        QVERIFY(LevelMeters::allowed(config(true, QStringLiteral("audio-mixer"))));
        QVERIFY(!LevelMeters::allowed(config(false, QStringLiteral("audio-mixer"))));
        QVERIFY(!LevelMeters::allowed(config(true, QStringLiteral("clock"))));
#endif
    }
};

QTEST_MAIN(TstPhoneboxLevelMeters)

#include "tst_phonebox_levelmeters.moc"
