

#ifndef RADIOLOGOS_HPP
#define RADIOLOGOS_HPP

// qt
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

// std
#include <functional>

/**
 * @brief El logo de una radio del control deck: la imagen que el usuario puso en su acción (una dirección http o https) o, si no hay o no se pudo bajar, un monograma.
 *
 * La descarga resuelve el nombre y rechaza cualquier dirección que no sea pública; las redirecciones se siguen a mano, con la misma comprobación. La búsqueda del logo en
 * directorios de radios en línea no está.
 */
class RadioLogos : public QObject
{
    Q_OBJECT

public:
    struct Logo
    {
        QByteArray bytes;
        bool fallback = false;
        QString mime;
    };

    explicit RadioLogos(QObject *parent = nullptr);

    static constexpr int MaxImageBytes = 2 * 1024 * 1024;
    static constexpr int MaxRedirects = 5;

    /// @brief El logo de la radio @p id de los ajustes @p config; @p done se llama una vez (con un logo vacío si @p id no es una radio).
    void get(const QJsonObject &config, const QString &id, std::function<void(Logo, bool)> done);

    /// @brief El tipo de imagen que dicen los primeros bytes (png, jpeg, gif, webp), o vacío si no es un raster conocido.
    static QString imageType(const QByteArray &bytes);

    /// @brief El monograma SVG de @p label: sus iniciales sobre un degradado que depende del nombre.
    static QByteArray monogram(const QString &label);

private:
    QHash<QString, Logo> cache_;
    QNetworkAccessManager network_;

    void download(const QUrl &url, int hops, std::function<void(QByteArray)> done);
};

#endif
