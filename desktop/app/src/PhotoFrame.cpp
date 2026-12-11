

// own
#include <ConfigStore.hpp>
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

PhotoFrame::PhotoFrame(const ConfigStore &config)
    : cache_(24)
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

    if (photos.value(QStringLiteral("folder")).toString().trimmed().isEmpty())
    {
        photos_.clear();
        photosKey_.clear();

        return {};
    }

    if (!shown())
        return {QStringLiteral("Add a Photo frame widget to a page to show photos"), {}};

    refresh();

    Listing out;

    for (const Photo &photo : photos_)
        out.ids.append(photo.id);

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

PhotoFrame::Picture PhotoFrame::picture(const QString &id)
{
    refresh();

    for (const Photo &photo : photos_)
    {
        if (photo.id != id)
            continue;

        if (const QByteArray *cached = cache_.object(id))
            return {*cached, {}, QStringLiteral("image/jpeg")};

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
        cache_.insert(id, new QByteArray(bytes), static_cast<int>(bytes.size() / 1024) + 1);

        return {bytes, {}, QStringLiteral("image/jpeg")};
    }

    return {{}, QStringLiteral("The photo is no longer there"), {}};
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

void PhotoFrame::refresh()
{
    const QJsonObject photos = config_.get().value(QStringLiteral("photos")).toObject();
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
