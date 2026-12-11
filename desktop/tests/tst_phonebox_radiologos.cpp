

// own
#include <RadioLogos.hpp>

// qt
#include <QTest>

class TstPhoneboxRadioLogos : public QObject
{
    Q_OBJECT

private slots:
    void monogramUsesInitials()
    {
        QVERIFY(RadioLogos::monogram(QStringLiteral("Radio Nacional (HD)")).contains(">RN</text>"));
        QVERIFY(RadioLogos::monogram(QStringLiteral("Cadena")).contains(">CA</text>"));
        QVERIFY(RadioLogos::monogram(QString()).contains(">FM</text>"));
        // el nombre se escapa: no entra marcado ajeno al SVG
        QVERIFY(!RadioLogos::monogram(QStringLiteral("<b>x")).contains("<b>"));
    }

    void onlyRasterImagesAreAccepted()
    {
        QCOMPARE(RadioLogos::imageType(QByteArray("\x89PNG\r\n\x1a\n....")), QStringLiteral("image/png"));
        QCOMPARE(RadioLogos::imageType(QByteArray("\xff\xd8\xff\xe0....")), QStringLiteral("image/jpeg"));
        QCOMPARE(RadioLogos::imageType(QByteArray("RIFF\0\0\0\0WEBPVP8 ", 16)), QStringLiteral("image/webp"));
        QVERIFY(RadioLogos::imageType(QByteArray("<svg onload=alert(1)></svg>")).isEmpty());
        QVERIFY(RadioLogos::imageType(QByteArray()).isEmpty());
    }
};

QTEST_MAIN(TstPhoneboxRadioLogos)

#include "tst_phonebox_radiologos.moc"
