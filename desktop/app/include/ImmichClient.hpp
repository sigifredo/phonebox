

#ifndef IMMICHCLIENT_HPP
#define IMMICHCLIENT_HPP

// qt
#include <QByteArray>
#include <QList>
#include <QNetworkAccessManager>
#include <QString>
#include <QUrl>

// std
#include <functional>

/**
 * @brief El cliente de un servidor Immich (fotos propias): los álbumes, las fotos de un álbum y la vista previa de una.
 *
 * Solo manda la clave de API en la cabecera `x-api-key` y nunca sigue una redirección, que la llevaría a otra dirección. Los mensajes de error no llevan la
 * dirección ni la clave.
 */
class ImmichClient
{
public:
    struct Album
    {
        int count = 0;
        QString id;
        QString name;
    };

    struct Asset
    {
        QString id;
        QString name;
    };

    ImmichClient(QNetworkAccessManager &network, const QUrl &server, const QString &key);

    static constexpr int MaxAlbums = 500;
    static constexpr qint64 MaxImageBytes = 12LL * 1024 * 1024;
    static constexpr qint64 MaxJsonBytes = 16LL * 1024 * 1024;
    static constexpr int MaxPages = 10;
    static constexpr int PageSize = 1000;
    static constexpr int TimeoutMs = 30000;

    /// @brief Las fotos (solo imágenes, sin las de la papelera) del álbum @p album, hasta @p limit.
    void albumAssets(const QString &album, int limit, std::function<void(QList<Asset>, QString)> done);

    /// @brief Los álbumes del servidor, por nombre.
    void albums(std::function<void(QList<Album>, QString)> done);

    /// @brief true si @p error es un fallo pasajero del servidor o de la red (no uno de la clave o del álbum).
    static bool isTransient(const QString &error);

    /// @brief La dirección del servidor con una barra final, o vacía si no es una dirección `http(s)://servidor` sin usuario, consulta ni fragmento.
    static QUrl parseServer(const QString &url);

    /// @brief La vista previa de la foto @p asset.
    void preview(const QString &asset, std::function<void(QByteArray, QString)> done);

private:
    QString key_;
    QNetworkAccessManager &network_;
    QUrl server_;

    static bool isGuid(const QString &text);
    void send(const QString &path, const QByteArray &json, qint64 max, std::function<void(QByteArray, QString)> done);
};

#endif
