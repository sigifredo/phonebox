

// own
#include <JpegSplitter.hpp>

JpegSplitter::JpegSplitter(qsizetype maxBytes)
    : max_(maxBytes)
{
}

QList<QByteArray> JpegSplitter::push(const QByteArray &data)
{
    QList<QByteArray> frames;

    // Una imagen que no acaba dentro del límite: se empieza de nuevo (y un trozo mayor que el límite se salta).
    if (buffer_.size() + data.size() > max_)
    {
        buffer_.clear();

        if (data.size() > max_)
            return frames;
    }

    buffer_.append(data);

    while (true)
    {
        const qsizetype start = buffer_.indexOf("\xff\xd8");

        if (start < 0)
        {
            // Un 0xFF suelto al final puede ser el principio de la marca de inicio.
            const bool tail = !buffer_.isEmpty() && static_cast<quint8>(buffer_.back()) == 0xff;

            buffer_ = tail ? QByteArray(1, '\xff') : QByteArray();

            return frames;
        }

        if (start > 0)
            buffer_.remove(0, start);

        // Dentro de un JPEG un 0xFF de los datos va seguido de 0x00: el primer FF D9 tras el inicio cierra la imagen.
        const qsizetype end = buffer_.indexOf("\xff\xd9", 2);

        if (end < 0)
            return frames;

        frames.append(buffer_.left(end + 2));
        buffer_.remove(0, end + 2);
    }
}
