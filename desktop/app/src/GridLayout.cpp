

// own
#include <GridLayout.hpp>

// qt
#include <QtGlobal>

QRect GridLayout::clamp(const QRect &rect, int minW, int minH, int cols, int rows)
{
    const int w = qBound(minW, rect.width(), cols);
    const int h = qBound(minH, rect.height(), rows);

    return QRect(qBound(0, rect.x(), cols - w), qBound(0, rect.y(), rows - h), w, h);
}

QRect GridLayout::firstFree(const QList<QRect> &others, int w, int h, int cols, int rows)
{
    for (int y = 0; y + h <= rows; ++y)
        for (int x = 0; x + w <= cols; ++x)
            if (fits(QRect(x, y, w, h), others, cols, rows))
                return QRect(x, y, w, h);

    return {};
}

bool GridLayout::fits(const QRect &rect, const QList<QRect> &others, int cols, int rows)
{
    if (rect.x() < 0 || rect.y() < 0 || rect.width() < 1 || rect.height() < 1 || rect.x() + rect.width() > cols || rect.y() + rect.height() > rows)
        return false;

    for (const QRect &other : others)
        if (rect.intersects(other))
            return false;

    return true;
}

int GridLayout::rowsFor(const QList<QRect> &rects, int minRows, int maxRows)
{
    int rows = minRows;

    for (const QRect &rect : rects)
        rows = qMax(rows, rect.y() + rect.height());

    return qMin(rows, maxRows);
}
