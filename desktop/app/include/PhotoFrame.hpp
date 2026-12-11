

#ifndef PHOTOFRAME_HPP
#define PHOTOFRAME_HPP

// qt
#include <QByteArray>
#include <QCache>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

class ConfigStore;

/**
 * @brief El marco de fotos del teléfono: las fotos de una carpeta (`photos.folder` en los ajustes), una a una y reducidas.
 *
 * El teléfono pide la lista de ids y luego cada foto por su id. Los ids cambian en cada ejecución del agente, para que un teléfono emparejado no pueda
 * comprobar nombres de archivo adivinados. Solo se leen carpetas locales; un enlace simbólico no se sigue.
 */
class PhotoFrame
{
public:
    /// @brief Lo que contesta `/api/photos`.
    struct Listing
    {
        QString error;
        QStringList ids;
    };

    /// @brief Una foto de la carpeta.
    struct Photo
    {
        QString caption;
        QString id;
        QString path;
    };

    /// @brief Lo que contesta `/api/photos/{id}`: la foto reducida y su tipo, o el motivo si no se pudo.
    struct Picture
    {
        QByteArray bytes;
        QString error;
        QString type;
    };

    explicit PhotoFrame(const ConfigStore &config);

    static constexpr int LongEdge = 1600;
    static constexpr int MaxDepth = 6;
    static constexpr int MaxFiles = 5000;
    static constexpr int MaxNameLength = 120;
    static constexpr qint64 MaxSourceBytes = 60LL * 1024 * 1024;
    static constexpr qint64 ScanEveryMs = 5LL * 60 * 1000;

    /// @brief El título de una foto a partir de su nombre de archivo.
    static QString captionOf(const QString &fileName);

    /// @brief Los ids de las fotos de la carpeta elegida.
    Listing list();

    /// @brief El nombre de la foto @p id sin carpeta ni extensión, solo si el widget @p widget (`páginaId/widgetId`) tiene «Mostrar el nombre del archivo»; si no, vacío.
    QString nameOf(const QString &id, const QString &widget) const;

    /// @brief La foto @p id reducida a @c LongEdge píxeles en su lado largo.
    Picture picture(const QString &id);

    /// @brief Las fotos de @p root (y de sus subcarpetas si @p subfolders), sin seguir enlaces ni pasar de @c MaxFiles. Con @p key se firman los ids.
    static QList<Photo> scan(const QString &root, bool subfolders, const QByteArray &key);

    /// @brief true si una página activa tiene un widget `photos` (o un fondo de fotos).
    bool shown() const;

private:
    QCache<QString, QByteArray> cache_;
    const ConfigStore &config_;
    QByteArray key_;
    QList<Photo> photos_;
    QString photosKey_;
    qint64 scannedAt_ = 0;

    void refresh();
};

#endif
