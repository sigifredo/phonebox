

// own
#include <QrCode.hpp>

// qt
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTest>

class TstPhoneboxQr : public QObject
{
    Q_OBJECT

private slots:
    void decodesWithAnIndependentReader()
    {
        // OpenCV (con su detector Aruco, más fiable que el clásico, que falla al azar con QR válidos), si está, decodifica los QR de varias versiones y tamaños (el reloj y los bloques de corrección cambian con ellas).
        const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));

        if (python.isEmpty() || QProcess::execute(python, {"-c", "import cv2, numpy"}) != 0)
            QSKIP("no hay OpenCV para decodificar");

        const QStringList texts{"hola", "phonebox://pair?v=1&pc=PC&fp=" + QString(64, QLatin1Char('a')) + "&port=8766&h=192.168.1.20&c=" + QString(22, QLatin1Char('b')), QString(300, QLatin1Char('x')), QString(700, QLatin1Char('y')) + "ñ", QString(1000, QLatin1Char('z'))};

        for (const QString &text : texts)
        {
            const QrCode qr = QrCode::encode(text);

            QVERIFY(qr.size() > 0);

            // Matriz como líneas de 0 y 1; el script la amplía con margen y la decodifica.
            QByteArray matrix;

            for (int y = 0; y < qr.size(); ++y)
            {
                for (int x = 0; x < qr.size(); ++x)
                    matrix.append(qr.dark(x, y) ? '1' : '0');

                matrix.append('\n');
            }

            QProcess process;

            process.start(python, {"-c",
                                   "import sys, cv2, numpy as np\n"
                                   "rows = sys.stdin.buffer.read().split()\n"
                                   "m = np.array([[1 - int(c) for c in r.decode()] for r in rows], dtype=np.uint8) * 255\n"
                                   "m = np.pad(m, 4, constant_values=255)\n"
                                   "m = cv2.resize(m, None, fx=8, fy=8, interpolation=cv2.INTER_NEAREST)\n"
                                   "detector = cv2.QRCodeDetectorAruco() if hasattr(cv2, 'QRCodeDetectorAruco') else cv2.QRCodeDetector()\n"
                                   "text, _, _ = detector.detectAndDecode(m)\n"
                                   "sys.stdout.buffer.write(text.encode())\n"});
            process.write(matrix);
            process.closeWriteChannel();

            QVERIFY(process.waitForFinished(20000));
            QCOMPARE(QString::fromUtf8(process.readAllStandardOutput()), text);
        }
    }

    void fixedPatterns()
    {
        const QrCode qr = QrCode::encode("PhoneBox");

        // Esquinas de los tres buscadores y el módulo oscuro fijo.
        QVERIFY(qr.dark(0, 0));
        QVERIFY(qr.dark(6, 0));
        QVERIFY(qr.dark(0, 6));
        QVERIFY(!qr.dark(1, 1));
        QVERIFY(qr.dark(2, 2));
        QVERIFY(qr.dark(qr.size() - 1, 0));
        QVERIFY(qr.dark(0, qr.size() - 1));
        QVERIFY(qr.dark(8, qr.size() - 8));
        // Sincronización.
        QVERIFY(qr.dark(8, 6));
        QVERIFY(!qr.dark(9, 6));
    }

    void sizesFollowTheVersion()
    {
        const QrCode small = QrCode::encode("hola");

        QCOMPARE(small.version(), 1);
        QCOMPARE(small.size(), 21);

        const QrCode link = QrCode::encode(QString(150, QLatin1Char('a')));

        QVERIFY(link.version() > 1);
        QCOMPARE(link.size(), link.version() * 4 + 17);
        QVERIFY(QrCode::encode(QString(5000, QLatin1Char('a'))).size() == 0);
    }

    void svgIsWellFormed()
    {
        const QString svg = QrCode::encode("hola").toSvg();

        QVERIFY(svg.startsWith(QStringLiteral("<svg ")));
        QVERIFY(svg.endsWith(QStringLiteral("</svg>")));
        QVERIFY(svg.contains(QStringLiteral("<path")));
    }
};

QTEST_GUILESS_MAIN(TstPhoneboxQr)

#include "tst_phonebox_qr.moc"
