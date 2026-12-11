

// own
#include <ConfigStore.hpp>
#include <ImmichClient.hpp>
#include <PanelWidgets.hpp>
#include <PhotoFrame.hpp>

// qt
#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QMessageAuthenticationCode>
#include <QPainter>
#include <QRandomGenerator>
#include <QStandardPaths>

namespace
{
    const QStringList Extensions{QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("webp"), QStringLiteral("gif")};

    QString idOf(const QByteArray &key, const QString &root, const QString &relative)
    {
        return QString::fromLatin1(QMessageAuthenticationCode::hash((root + QLatin1Char('\0') + relative).toUtf8(), key, QCryptographicHash::Sha256).toHex().left(24));
    }
} // namespace

PhotoFrame::PhotoFrame(const ConfigStore &config, QObject *parent)
    : QObject(parent)
    , cache_(24)
    , config_(config)
{
    key_.resize(32);

    for (int i = 0; i < key_.size(); ++i)
        key_[i] = static_cast<char>(QRandomGenerator::system()->generate() & 0xff);
}

QString PhotoFrame::captionOf(const QString &fileName)
{
    QString name = QFileInfo(fileName).completeBaseName().trimmed();

    return name.size() > MaxNameLength ? name.left(MaxNameLength) : name;
}

PhotoFrame::Listing PhotoFrame::list()
{
    const QJsonObject photos = config_.get().value(QStringLiteral("photos")).toObject();
    const bool immich = photos.value(QStringLiteral("source")).toString() == QLatin1String("immich");
    const bool configured = immich ? (!ImmichClient::parseServer(photos.value(QStringLiteral("immichUrl")).toString()).isEmpty() && !photos.value(QStringLiteral("immichKey")).toString().isEmpty() && !photos.value(QStringLiteral("immichAlbum")).toString().isEmpty()) : !photos.value(QStringLiteral("folder")).toString().trimmed().isEmpty();

    if (!configured)
    {
        photos_.clear();
        photosKey_.clear();

        return {};
    }

    if (!shown())
        return {QStringLiteral("Add a Photo frame widget to a page to show photos"), {}, false};

    refresh();

    Listing out;

    for (const Photo &photo : photos_)
        out.ids.append(photo.id);

    if (immich)
    {
        out.scanning = photos_.isEmpty() && scanning_;
        out.error = out.ids.isEmpty() && !out.scanning ? error_ : QString();

        return out;
    }

    if (out.ids.isEmpty())
        out.error = QStringLiteral("There are no photos in the chosen folder");

    return out;
}

QString PhotoFrame::nameOf(const QString &id, const QString &widget) const
{
    bool found = false;
    const QJsonObject options = PanelWidgets::find(config_, widget, QStringLiteral("photos"), &found);

    if (!found || !options.value(QStringLiteral("filename")).toBool())
        return {};

    for (const Photo &photo : photos_)
        if (photo.id == id)
            return photo.caption;

    return {};
}

void PhotoFrame::picture(const QString &id, std::function<void(Picture)> done)
{
    refresh();

    const Photo *found = nullptr;

    for (const Photo &photo : photos_)
        if (photo.id == id)
            found = &photo;

    if (found == nullptr)
    {
        done({{}, QStringLiteral("The photo is no longer there"), {}});

        return;
    }

    if (const QByteArray *cached = cache_.object(id))
    {
        done({*cached, {}, QStringLiteral("image/jpeg")});

        return;
    }

    const QJsonObject photos = config_.get().value(QStringLiteral("photos")).toObject();

    if (photos.value(QStringLiteral("source")).toString() != QLatin1String("immich"))
    {
        done(fromFolder(*found));

        return;
    }

    const QUrl server = ImmichClient::parseServer(photos.value(QStringLiteral("immichUrl")).toString());
    auto *client = new ImmichClient(network_, server, photos.value(QStringLiteral("immichKey")).toString());

    client->preview(found->path, [this, client, id, done = std::move(done)](QByteArray bytes, QString error) {
        delete client;

        if (bytes.isEmpty())
        {
            // Solo los mensajes que no nombran dirección ni clave ayudan a arreglar los ajustes.
            done({{}, error.contains(QStringLiteral("API key")) ? error : QStringLiteral("That photo can't be shown"), {}});

            return;
        }

        QBuffer buffer(&bytes);
        QImageReader reader(&buffer);
        const QSize size = reader.size();

        if (!size.isValid())
        {
            done({{}, QStringLiteral("That photo can't be shown"), {}});

            return;
        }

        if (size.width() > 8192 || size.height() > 8192 || static_cast<qint64>(size.width()) * size.height() > 4096LL * 4096)
        {
            done({{}, QStringLiteral("That photo is too large to show"), {}});

            return;
        }

        // El servidor ya manda una vista previa reducida: se entrega tal cual, con su tipo.
        const QString type = QStringLiteral("image/") + QString::fromLatin1(reader.format() == "jpg" ? QByteArray("jpeg") : reader.format());

        cache_.insert(id, new QByteArray(bytes), static_cast<int>(bytes.size() / 1024) + 1);
        done({bytes, {}, type});
    });
}

QList<PhotoFrame::Photo> PhotoFrame::scan(const QString &root, bool subfolders, const QByteArray &key)
{
    QList<Photo> out;
    const QDir base(root);

    if (!base.exists())
        return out;

    const QString full = base.canonicalPath();
    QDirIterator it(full, QDir::Files | QDir::NoSymLinks | QDir::NoDotAndDotDot, subfolders ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);

    while (it.hasNext() && out.size() < MaxFiles)
    {
        const QFileInfo info(it.next());
        const QString relative = base.relativeFilePath(info.filePath());

        if (relative.count(QLatin1Char('/')) > MaxDepth || info.isHidden() || info.size() <= 0 || info.size() > MaxSourceBytes || !Extensions.contains(info.suffix().toLower()))
            continue;

        out.append(Photo{captionOf(info.fileName()), idOf(key, full, relative), info.filePath()});
    }

    return out;
}

bool PhotoFrame::shown() const
{
    if (!config_.widgets(QStringLiteral("photos")).isEmpty())
        return true;

    for (const QJsonValue &page : config_.get().value(QStringLiteral("pages")).toArray())
    {
        const QJsonObject bg = page.toObject().value(QStringLiteral("photoBg")).toObject();

        if (page.toObject().value(QStringLiteral("enabled")).toBool(true) && bg.value(QStringLiteral("enabled")).toBool() && bg.value(QStringLiteral("source")).toString() != QLatin1String("image"))
            return true;
    }

    return false;
}

PhotoFrame::Picture PhotoFrame::fromFolder(const Photo &photo)
{
    QImageReader reader(photo.path);

    reader.setAutoTransform(true);

    const QSize size = reader.size();

    // Una foto enorme se reduce al leerla, sin decodificarla entera.
    if (size.isValid() && qMax(size.width(), size.height()) > LongEdge)
        reader.setScaledSize(size.scaled(LongEdge, LongEdge, Qt::KeepAspectRatio));

    QImage image = reader.read();

    if (image.isNull())
        return {{}, QStringLiteral("The photo can't be shown"), {}};

    if (qMax(image.width(), image.height()) > LongEdge)
        image = image.scaled(LongEdge, LongEdge, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    // La transparencia se pone sobre negro: el marco no tiene fondo propio.
    if (image.hasAlphaChannel())
    {
        QImage flat(image.size(), QImage::Format_RGB32);

        flat.fill(Qt::black);

        QPainter painter(&flat);

        painter.drawImage(0, 0, image);
        painter.end();

        image = flat;
    }

    QByteArray bytes;
    QBuffer buffer(&bytes);

    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "JPEG", 85);
    cache_.insert(photo.id, new QByteArray(bytes), static_cast<int>(bytes.size() / 1024) + 1);

    return {bytes, {}, QStringLiteral("image/jpeg")};
}

void PhotoFrame::refresh()
{
    const QJsonObject photos = config_.get().value(QStringLiteral("photos")).toObject();

    if (photos.value(QStringLiteral("source")).toString() == QLatin1String("immich"))
    {
        const QUrl server = ImmichClient::parseServer(photos.value(QStringLiteral("immichUrl")).toString());
        const QString apiKey = photos.value(QStringLiteral("immichKey")).toString();
        const QString album = photos.value(QStringLiteral("immichAlbum")).toString();
        const QString immichKey = QStringLiteral("immich\n%1\n%2\n%3").arg(server.toString(), album, QString::fromLatin1(QCryptographicHash::hash(apiKey.toUtf8(), QCryptographicHash::Sha256).toHex().left(16)));
        const qint64 at = QDateTime::currentMSecsSinceEpoch();

        if (immichKey == photosKey_ && (scanning_ || at - scannedAt_ < ScanEveryMs))
            return;

        if (immichKey != photosKey_)
        {
            // Otro servidor, álbum o clave: lo del anterior no vale.
            ++generation_;
            cache_.clear();
            photos_.clear();
            error_.clear();
            scanning_ = false;
        }

        photosKey_ = immichKey;
        scanImmich(immichKey, server, apiKey, album);

        return;
    }

    const QString root = photos.value(QStringLiteral("folder")).toString().trimmed();
    const bool subfolders = photos.value(QStringLiteral("subfolders")).toBool(true);
    const QString key = root + QLatin1Char('|') + (subfolders ? QStringLiteral("1") : QStringLiteral("0"));
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (key == photosKey_ && now - scannedAt_ < ScanEveryMs)
        return;

    if (key != photosKey_)
        cache_.clear();

    photosKey_ = key;
    scannedAt_ = now;
    photos_ = root.isEmpty() ? QList<Photo>() : scan(root, subfolders, key_);
}

void PhotoFrame::scanImmich(const QString &key, const QUrl &server, const QString &apiKey, const QString &album)
{
    scanning_ = true;

    const int generation = generation_;
    auto *client = new ImmichClient(network_, server, apiKey);

    client->albumAssets(album, MaxFiles, [this, client, key, album, generation](QList<ImmichClient::Asset> assets, QString error) {
        delete client;

        // Una lectura de antes de un cambio de ajustes no escribe nada.
        if (generation != generation_ || key != photosKey_)
            return;

        scanning_ = false;
        scannedAt_ = QDateTime::currentMSecsSinceEpoch();

        // Un servidor que no contesta ahora no vacía un pase de fotos que ya se estaba viendo.
        if (!error.isEmpty() && ImmichClient::isTransient(error) && !photos_.isEmpty())
            return;

        QList<Photo> photos;

        for (const ImmichClient::Asset &asset : assets)
            photos.append(Photo{captionOf(asset.name), idOf(key_, QStringLiteral("immich:") + album, asset.id), asset.id});

        photos_ = photos;
        error_ = !error.isEmpty() ? error : (photos.isEmpty() ? QStringLiteral("No photos in the album") : QString());
    });
}
