

// own
#include <ImmichClient.hpp>
#include <PhotoFrame.hpp>

// qt
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>

class TstPhoneboxPhotos : public QObject
{
    Q_OBJECT

private slots:
    void aMissingFolderHasNoPhotos() { QVERIFY(PhotoFrame::scan(QStringLiteral("/no/existe/de/verdad"), true, QByteArrayLiteral("k")).isEmpty()); }

    void captionIsTheNameWithoutExtension()
    {
        QCOMPARE(PhotoFrame::captionOf(QStringLiteral("Playa 2024.jpeg")), QStringLiteral("Playa 2024"));
        QCOMPARE(PhotoFrame::captionOf(QString(300, QLatin1Char('x')) + QStringLiteral(".jpg")).size(), int(PhotoFrame::MaxNameLength));
    }

    void listsOnlyPicturesWithStableIdsPerKey()
    {
        QTemporaryDir dir;

        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("sub")));
        QVERIFY(QImage(10, 10, QImage::Format_RGB32).save(dir.filePath(QStringLiteral("a.jpg"))));
        QVERIFY(QImage(10, 10, QImage::Format_RGB32).save(dir.filePath(QStringLiteral("sub/b.png"))));

        QFile note(dir.filePath(QStringLiteral("nota.txt")));

        QVERIFY(note.open(QIODevice::WriteOnly));
        note.write("no soy una foto");
        note.close();

        const QList<PhotoFrame::Photo> all = PhotoFrame::scan(dir.path(), true, QByteArrayLiteral("k1"));
        const QList<PhotoFrame::Photo> top = PhotoFrame::scan(dir.path(), false, QByteArrayLiteral("k1"));
        const QList<PhotoFrame::Photo> other = PhotoFrame::scan(dir.path(), false, QByteArrayLiteral("k2"));

        QCOMPARE(all.size(), 2);
        QCOMPARE(top.size(), 1);
        QCOMPARE(top[0].id, PhotoFrame::scan(dir.path(), false, QByteArrayLiteral("k1"))[0].id);
        // con otra clave los ids cambian: no se pueden adivinar nombres de archivo
        QVERIFY(top[0].id != other[0].id);
        QVERIFY(!top[0].id.contains(QStringLiteral("a.jpg")));
    }

    void immichAddressesAreChecked()
    {
        QCOMPARE(ImmichClient::parseServer(QStringLiteral(" http://192.168.1.10:2283// ")).toString(), QStringLiteral("http://192.168.1.10:2283/"));
        QVERIFY(ImmichClient::parseServer(QStringLiteral("ftp://host")).isEmpty());
        QVERIFY(ImmichClient::parseServer(QStringLiteral("http://user:pw@host")).isEmpty());
        QVERIFY(ImmichClient::parseServer(QStringLiteral("http://host/?a=1")).isEmpty());
        QVERIFY(ImmichClient::parseServer(QString()).isEmpty());
    }

    void immichTransientErrors()
    {
        QVERIFY(ImmichClient::isTransient(QStringLiteral("The Immich server can't be reached")));
        QVERIFY(ImmichClient::isTransient(QStringLiteral("The Immich server answered 503")));
        QVERIFY(!ImmichClient::isTransient(QStringLiteral("The Immich server rejected the API key")));
    }
};

QTEST_MAIN(TstPhoneboxPhotos)

#include "tst_phonebox_photos.moc"
