

// own
#include <ConfigStore.hpp>
#include <GridLayout.hpp>
#include <PageCanvas.hpp>
#include <WidgetCatalog.hpp>

// qt
#include <QGraphicsRectItem>
#include <QGraphicsSimpleTextItem>
#include <QMouseEvent>
#include <QPalette>

namespace
{
    /// @brief La esquina de abajo a la derecha que se agarra para estirar, en píxeles.
    constexpr int Handle = 14;

    QString uniqueWidgetId(const QString &type, const QList<QJsonObject> &widgets)
    {
        QStringList taken;

        for (const QJsonObject &widget : widgets)
            taken.append(widget.value(QStringLiteral("id")).toString());

        QString id = type;

        for (int n = 2; taken.contains(id); ++n)
            id = QStringLiteral("%1-%2").arg(type).arg(n);

        return id;
    }
} // namespace

PageCanvas::PageCanvas(QWidget *parent)
    : QGraphicsView(parent)
{
    setScene(&scene_);
    setAlignment(Qt::AlignLeft | Qt::AlignTop);
    setRenderHint(QPainter::Antialiasing);
    setMouseTracking(true);
}

bool PageCanvas::addWidget(const QString &type)
{
    const WidgetCatalog::Info *info = WidgetCatalog::find(type);

    if (!info)
        return false;

    const int w = qMin(info->w, cols_);
    const QRect free = GridLayout::firstFree(others(-1), w, info->h, cols_, ConfigStore::MaxRows);

    if (free.isNull())
        return false;

    QJsonObject widget{{"id", uniqueWidgetId(type, widgets_)}, {"type", type}, {"x", free.x()}, {"y", free.y()}, {"w", free.width()}, {"h", free.height()}, {"options", WidgetCatalog::defaultOptions(type)}};

    widgets_.append(widget);
    select(static_cast<int>(widgets_.size()) - 1);
    redraw();
    emit modified();

    return true;
}

int PageCanvas::cols() const { return cols_; }

void PageCanvas::removeSelected()
{
    if (selected_ < 0 || selected_ >= widgets_.size())
        return;

    widgets_.removeAt(selected_);
    select(-1);
    redraw();
    emit modified();
}

void PageCanvas::select(int index)
{
    const int next = index >= 0 && index < widgets_.size() ? index : -1;

    if (next == selected_)
        return;

    selected_ = next;
    redraw();
    emit selectionChanged(selected_);
}

int PageCanvas::selected() const { return selected_; }

void PageCanvas::setOptions(int index, const QJsonObject &options)
{
    if (index >= 0 && index < widgets_.size())
        widgets_[index][QStringLiteral("options")] = options;
}

void PageCanvas::setWidgets(const QJsonArray &widgets, bool upright)
{
    widgets_.clear();
    cols_ = upright ? ConfigStore::UprightCols : ConfigStore::Cols;
    selected_ = -1;

    for (const QJsonValue &value : widgets)
        widgets_.append(value.toObject());

    fitWidth();
    redraw();
    emit selectionChanged(-1);
}

QJsonArray PageCanvas::widgets() const
{
    QJsonArray out;

    for (const QJsonObject &widget : widgets_)
        out.append(widget);

    return out;
}

void PageCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (drag_ == Drag::None || selected_ < 0)
    {
        QGraphicsView::mouseMoveEvent(event);

        return;
    }

    const QPointF pos = mapToScene(event->pos());
    const WidgetCatalog::Info *info = WidgetCatalog::find(widgets_[selected_].value(QStringLiteral("type")).toString());
    const QRect current = rectOf(selected_);
    QRect target = current;

    if (drag_ == Drag::Move)
    {
        target.moveTo(qFloor(pos.x() / Cell) - grabOffset_.x(), qFloor(pos.y() / Cell) - grabOffset_.y());
    }
    else
    {
        // El tamaño sigue a la celda bajo el ratón.
        target.setWidth(qFloor(pos.x() / Cell) - current.x() + 1);
        target.setHeight(qFloor(pos.y() / Cell) - current.y() + 1);
    }

    target = GridLayout::clamp(target, drag_ == Drag::Resize && info ? info->minW : target.width(), drag_ == Drag::Resize && info ? info->minH : target.height(), cols_, ConfigStore::MaxRows);

    if (target != current && GridLayout::fits(target, others(selected_), cols_, ConfigStore::MaxRows))
    {
        setRect(selected_, target);
        dragged_ = true;
        redraw();
    }
}

void PageCanvas::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
    {
        QGraphicsView::mousePressEvent(event);

        return;
    }

    const QPointF pos = mapToScene(event->pos());
    const QPoint cell(qFloor(pos.x() / Cell), qFloor(pos.y() / Cell));
    const int hit = at(cell, pos);

    select(hit);
    drag_ = Drag::None;
    dragged_ = false;

    if (hit < 0)
        return;

    const QRect rect = rectOf(hit);

    // La esquina de abajo a la derecha estira; el resto del widget lo mueve.
    const QPointF corner((rect.x() + rect.width()) * Cell, (rect.y() + rect.height()) * Cell);

    drag_ = (corner.x() - pos.x() < Handle && corner.y() - pos.y() < Handle) ? Drag::Resize : Drag::Move;
    grabOffset_ = cell - rect.topLeft();
}

void PageCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (drag_ != Drag::None && dragged_)
        emit modified();

    drag_ = Drag::None;
    QGraphicsView::mouseReleaseEvent(event);
}

void PageCanvas::resizeEvent(QResizeEvent *event)
{
    QGraphicsView::resizeEvent(event);
    fitWidth();
}

int PageCanvas::at(const QPoint &cell, const QPointF &) const
{
    // El de más arriba gana si se pisan (no debería pasar).
    for (int i = static_cast<int>(widgets_.size()) - 1; i >= 0; --i)
        if (rectOf(i).contains(cell))
            return i;

    return -1;
}

void PageCanvas::fitWidth()
{
    // Las columnas siempre caben a lo ancho: la escala sigue al tamaño de la vista (el ratón se traduce con mapToScene).
    const qreal available = viewport()->width() - 2;
    const qreal scale = qBound<qreal>(0.4, available / (cols_ * Cell), 1.6);

    setTransform(QTransform::fromScale(scale, scale));
}

QList<QRect> PageCanvas::others(int except) const
{
    QList<QRect> out;

    for (int i = 0; i < widgets_.size(); ++i)
        if (i != except)
            out.append(rectOf(i));

    return out;
}

QRect PageCanvas::rectOf(int index) const
{
    const QJsonObject &widget = widgets_[index];

    return QRect(widget.value(QStringLiteral("x")).toInt(), widget.value(QStringLiteral("y")).toInt(), widget.value(QStringLiteral("w")).toInt(1), widget.value(QStringLiteral("h")).toInt(1));
}

void PageCanvas::redraw()
{
    scene_.clear();
    rows_ = rowsFor();

    const QPalette palette = this->palette();
    const QPen grid(palette.color(QPalette::Mid), 0);

    scene_.setSceneRect(0, 0, cols_ * Cell, rows_ * Cell);
    scene_.addRect(0, 0, cols_ * Cell, rows_ * Cell, grid, palette.color(QPalette::Base));

    for (int x = 1; x < cols_; ++x)
        scene_.addLine(x * Cell, 0, x * Cell, rows_ * Cell, grid);

    for (int y = 1; y < rows_; ++y)
        scene_.addLine(0, y * Cell, cols_ * Cell, y * Cell, grid);

    for (int i = 0; i < widgets_.size(); ++i)
    {
        const QRect rect = rectOf(i);
        const WidgetCatalog::Info *info = WidgetCatalog::find(widgets_[i].value(QStringLiteral("type")).toString());
        QColor fill = palette.color(QPalette::Highlight);

        fill.setAlpha(i == selected_ ? 150 : 70);

        auto *box = scene_.addRect(rect.x() * Cell + 2, rect.y() * Cell + 2, rect.width() * Cell - 4, rect.height() * Cell - 4, QPen(palette.color(QPalette::Highlight), i == selected_ ? 2 : 1), fill);
        auto *text = scene_.addSimpleText(info ? QStringLiteral("%1 %2").arg(info->icon, info->name) : widgets_[i].value(QStringLiteral("type")).toString());

        text->setBrush(palette.color(QPalette::Text));
        text->setPos(rect.x() * Cell + 8, rect.y() * Cell + 6);
        text->setParentItem(box);

        // La esquina para estirar.
        scene_.addRect((rect.x() + rect.width()) * Cell - Handle - 2, (rect.y() + rect.height()) * Cell - Handle - 2, Handle, Handle, Qt::NoPen, palette.color(QPalette::Highlight));
    }
}

int PageCanvas::rowsFor() const
{
    QList<QRect> rects;

    for (int i = 0; i < widgets_.size(); ++i)
        rects.append(rectOf(i));

    // Una fila más que lo usado, para poder arrastrar hacia abajo.
    return GridLayout::rowsFor(rects, 6, ConfigStore::MaxRows - 1) + 1;
}

void PageCanvas::setRect(int index, const QRect &rect)
{
    QJsonObject &widget = widgets_[index];

    widget[QStringLiteral("x")] = rect.x();
    widget[QStringLiteral("y")] = rect.y();
    widget[QStringLiteral("w")] = rect.width();
    widget[QStringLiteral("h")] = rect.height();
}
