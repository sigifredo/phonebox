

#ifndef MEDIAART_HPP
#define MEDIAART_HPP

// qt
#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

/**
 * @brief La carátula de lo que suena: la que el reproductor anuncia por MPRIS (`mpris:artUrl`), de un archivo o de una dirección https pública.
 *
 * Se carga una vez por carátula, sin bloquear, con un tope de 5 MB y solo si es una imagen de verdad (se mira la firma del archivo, no lo que diga la
 * dirección). Una dirección https solo se pide si su nombre se resuelve a direcciones públicas: una pestaña del navegador puede anunciar la carátula que
 * quiera, y no debe poder hacer que el agente mire la red local. Mientras no haya carátula (o cargue otra) `id()` es 0.
 */
class MediaArt : public QObject
{
    Q_OBJECT

public:
    explicit MediaArt(QObject *parent = nullptr);

    static constexpr int MaxBytes = 5 * 1024 * 1024;

    /// @brief Los bytes de la imagen, o vacío.
    QByteArray bytes() const;

    /// @brief Cambia al número de carátula cada vez que carga una distinta; 0 si no hay.
    int id() const;

    QString mime() const;

    /// @brief El tipo de la imagen que dice su firma (`image/png`, `image/jpeg`, `image/webp`, `image/gif`), o vacío si no es una imagen.
    static QString mimeOf(const QByteArray &data);

    /// @brief Pide la carátula de @p url (vacío: no hay). Si es la misma que ya está, no hace nada.
    void request(const QString &url);

private:
    QByteArray bytes_;
    int generation_ = 0;
    int id_ = 0;
    QString mime_;
    QNetworkAccessManager network_;
    QString url_;

    void finish(const QString &url, const QByteArray &data);
};

#endif
