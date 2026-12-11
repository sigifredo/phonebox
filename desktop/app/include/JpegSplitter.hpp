

#ifndef JPEGSPLITTER_HPP
#define JPEGSPLITTER_HPP

// qt
#include <QByteArray>
#include <QList>

/**
 * @brief Separa una sucesión de imágenes JPEG pegadas una tras otra (la salida `image2pipe` de ffmpeg) y devuelve cada una entera.
 */
class JpegSplitter
{
public:
    explicit JpegSplitter(qsizetype maxBytes = DefaultMax);

    static constexpr qsizetype DefaultMax = 4 * 1024 * 1024;

    /// @brief Añade datos y devuelve las imágenes que quedaron completas. Una que no acaba dentro del límite se descarta y se empieza de nuevo.
    QList<QByteArray> push(const QByteArray &data);

private:
    QByteArray buffer_;
    qsizetype max_;
};

#endif
