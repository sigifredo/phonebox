

// own
#include <QrView.hpp>

// qt
#include <QPainter>

namespace
{
    constexpr int Border = 4;
    constexpr int Side = 240;
} // namespace

QrView::QrView(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(Side, Side);
}

void QrView::setText(const QString &text)
{
    code_ = QrCode::encode(text);
    update();
}

QSize QrView::sizeHint() const { return {Side, Side}; }

void QrView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);

    painter.fillRect(rect(), Qt::white);

    const int n = code_.size();

    if (n == 0)
        return;

    // Módulos enteros en pantalla: los bordes se mantienen nítidos y el lector no los confunde.
    const int cell = qMax(1, Side / (n + Border * 2));
    const int offset = (Side - cell * (n + Border * 2)) / 2 + cell * Border;

    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            if (code_.dark(x, y))
                painter.fillRect(offset + x * cell, offset + y * cell, cell, cell, Qt::black);
}
