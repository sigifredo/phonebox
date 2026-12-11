

// own
#include <CameraFeeds.hpp>
#include <JpegSplitter.hpp>

// qt
#include <QJsonObject>
#include <QTest>

class TstPhoneboxCameras : public QObject
{
    Q_OBJECT

private:
    static QByteArray jpeg(char fill, int size) { return QByteArray("\xff\xd8", 2) + QByteArray(size, fill) + QByteArray("\xff\xd9", 2); }

private slots:
    void argumentsForceTcpOverTls()
    {
        const QStringList tls = CameraFeeds::arguments(QJsonObject{{"url", "rtsps://h/x"}, {"transport", "udp"}, {"fps", 99}});
        const QStringList udp = CameraFeeds::arguments(QJsonObject{{"url", "rtsp://h/x"}, {"transport", "udp"}, {"fps", 3}});

        QCOMPARE(tls[tls.indexOf(QStringLiteral("-rtsp_transport")) + 1], QStringLiteral("tcp"));
        QCOMPARE(udp[udp.indexOf(QStringLiteral("-rtsp_transport")) + 1], QStringLiteral("udp"));
        QVERIFY(tls.join(QLatin1Char(' ')).contains(QStringLiteral("fps=10")));
    }

    void classifiesFfmpegErrors()
    {
        QCOMPARE(CameraFeeds::classify(QStringLiteral("Server returned 401 Unauthorized (authorization failed)")), QStringLiteral("login"));
        QCOMPARE(CameraFeeds::classify(QStringLiteral("Connection to tcp://10.0.0.9:554 failed: Connection refused")), QStringLiteral("unreachable"));
        // un 401 suelto dentro de una dirección no es un error de acceso
        QCOMPARE(CameraFeeds::classify(QStringLiteral("[rtsp @ 0x55d4401a2b0c] algo raro en :5401")), QStringLiteral("no-picture"));
    }

    void dropsAnImageThatNeverEnds()
    {
        JpegSplitter splitter(1000);

        QVERIFY(splitter.push(QByteArray("\xff\xd8", 2) + QByteArray(900, 'x')).isEmpty());
        QVERIFY(splitter.push(QByteArray(500, 'y')).isEmpty());
        // después sigue entendiendo una imagen buena
        QCOMPARE(splitter.push(jpeg('z', 10)).size(), 1);
    }

    void masksSecrets()
    {
        const QString url = QStringLiteral("rtsp://admin:secreta@camara.local:554/stream?token=abc");
        const QString text = CameraFeeds::mask(QStringLiteral("fallo en ") + url + QStringLiteral(" y rtsp://u:p@otro/x?password=zzz"), url);

        QVERIFY(!text.contains(QStringLiteral("secreta")));
        QVERIFY(!text.contains(QStringLiteral("zzz")));
        QVERIFY(!text.contains(QStringLiteral("camara.local")));
    }

    void onlyRtspAddressesAreValid()
    {
        QVERIFY(CameraFeeds::validUrl(QStringLiteral("rtsp://host/x")));
        QVERIFY(CameraFeeds::validUrl(QStringLiteral("rtsps://host:322/x")));
        QVERIFY(!CameraFeeds::validUrl(QStringLiteral("http://host/x")));
        QVERIFY(!CameraFeeds::validUrl(QStringLiteral("file:///etc/passwd")));
        QVERIFY(!CameraFeeds::validUrl(QStringLiteral("rtsp://")));
    }

    void skipsGarbageBeforeTheStart() { QCOMPARE(JpegSplitter().push(QByteArray("basura") + jpeg('q', 5)).size(), 1); }

    void splitsPicturesAcrossChunks()
    {
        JpegSplitter splitter;
        const QByteArray first = jpeg('a', 100);
        const QByteArray second = jpeg('b', 50);
        const QByteArray all = first + second;
        QList<QByteArray> got;

        // trozos de 37 bytes: ninguna imagen llega entera de una vez
        for (qsizetype at = 0; at < all.size(); at += 37)
            got += splitter.push(all.mid(at, 37));

        QCOMPARE(got.size(), 2);
        QCOMPARE(got[0], first);
        QCOMPARE(got[1], second);
    }
};

QTEST_MAIN(TstPhoneboxCameras)

#include "tst_phonebox_cameras.moc"
