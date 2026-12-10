

#ifndef QRCODE_HPP
#define QRCODE_HPP

// qt
#include <QByteArray>
#include <QList>
#include <QString>

/**
 * @brief Codificador de códigos QR (modo bytes, corrección de errores M, versiones 1 a 40), sin dependencias.
 *
 * Sirve para el enlace de emparejamiento y para el de descarga de la app. Sigue el algoritmo de ISO/IEC 18004.
 */
class QrCode
{
public:
    /// @brief true si @p x, @p y es un módulo oscuro. Fuera de la matriz, false.
    bool dark(int x, int y) const;

    /// @brief Codifica @p text (UTF-8). Vacío si no cabe en la versión 40.
    static QrCode encode(const QString &text);

    /// @brief Lado de la matriz en módulos, o 0 si no se pudo codificar.
    int size() const;

    /// @brief Dibujo SVG con margen de silencio de 4 módulos y @p scale píxeles por módulo.
    QString toSvg(int scale = 8) const;

    /// @brief La versión (1 a 40), o 0 si no se pudo codificar.
    int version() const;

private:
    QList<QList<bool>> modules_;
    QList<QList<bool>> reserved_;
    int version_ = 0;

    QrCode() = default;

    void applyMask(int mask);
    void drawCodewords(const QByteArray &codewords);
    void drawFormatBits(int mask);
    void drawFunctionPatterns();
    void drawVersion();
    long penalty() const;
    void setFunction(int x, int y, bool dark);
};

#endif
