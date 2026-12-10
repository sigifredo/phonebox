

#ifndef GRIDLAYOUT_HPP
#define GRIDLAYOUT_HPP

// qt
#include <QList>
#include <QRect>

/**
 * @brief La rejilla de una página: dónde cabe un widget y dónde queda libre. No sabe nada de la pantalla, así que se puede probar sola.
 */
class GridLayout
{
public:
    GridLayout() = delete;

    /// @brief @p rect metido en la rejilla (sin salirse) y con al menos @p minW x @p minH.
    static QRect clamp(const QRect &rect, int minW, int minH, int cols, int rows);

    /// @brief El primer sitio libre para un widget de @p w x @p h, buscando por filas de arriba abajo. Un rectángulo nulo si no cabe en @p rows filas.
    static QRect firstFree(const QList<QRect> &others, int w, int h, int cols, int rows);

    /// @brief true si @p rect cabe en la rejilla de @p cols columnas y @p rows filas y no pisa a ninguno de @p others.
    static bool fits(const QRect &rect, const QList<QRect> &others, int cols, int rows);

    /// @brief Las filas que hacen falta para @p rects, con un mínimo de @p minRows y un máximo de @p maxRows.
    static int rowsFor(const QList<QRect> &rects, int minRows, int maxRows);
};

#endif
