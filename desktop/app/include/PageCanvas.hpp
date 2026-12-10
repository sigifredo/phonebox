

#ifndef PAGECANVAS_HPP
#define PAGECANVAS_HPP

// qt
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>

/**
 * @brief El lienzo de una página: la rejilla con sus widgets, que se mueven y cambian de tamaño con el ratón.
 *
 * Un widget se arrastra por dentro y se estira desde la esquina de abajo a la derecha. Nunca se sale de la rejilla ni pisa a otro, y no baja
 * del tamaño mínimo de su tipo.
 */
class PageCanvas : public QGraphicsView
{
    Q_OBJECT

public:
    explicit PageCanvas(QWidget *parent = nullptr);

    /// @brief Tamaño en píxeles de una celda.
    static constexpr int Cell = 44;

    /// @brief Pone un widget de @p type en el primer sitio libre, con sus opciones por defecto. false si ya no cabe.
    bool addWidget(const QString &type);

    /// @brief Columnas de la rejilla.
    int cols() const;

    /// @brief Quita el widget seleccionado.
    void removeSelected();

    /// @brief Selecciona el widget @p index (-1: ninguno).
    void select(int index);

    /// @brief Índice del widget seleccionado, o -1.
    int selected() const;

    /// @brief Cambia las opciones del widget @p index.
    void setOptions(int index, const QJsonObject &options);

    /// @brief Muestra @p widgets en una rejilla de 12 columnas, o de 6 si la página es vertical (@p upright).
    void setWidgets(const QJsonArray &widgets, bool upright);

    /// @brief Los widgets tal como están ahora, con todo lo que traían además de su posición.
    QJsonArray widgets() const;

signals:
    /// @brief Se movió, estiró, añadió o quitó un widget.
    void modified();

    /// @brief Cambió la selección.
    void selectionChanged(int index);

protected:
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    enum class Drag
    {
        None,
        Move,
        Resize
    };

    int cols_ = 12;
    Drag drag_ = Drag::None;
    bool dragged_ = false;
    QPoint grabOffset_;
    int rows_ = 6;
    QGraphicsScene scene_;
    int selected_ = -1;
    QList<QJsonObject> widgets_;

    int at(const QPoint &cell, const QPointF &scenePos) const;
    void fitWidth();
    QList<QRect> others(int except) const;
    QRect rectOf(int index) const;
    void redraw();
    int rowsFor() const;
    void setRect(int index, const QRect &rect);
};

#endif
