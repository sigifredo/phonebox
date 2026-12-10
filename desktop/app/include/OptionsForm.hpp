

#ifndef OPTIONSFORM_HPP
#define OPTIONSFORM_HPP

// own
#include <WidgetCatalog.hpp>

// qt
#include <QFormLayout>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QWidget>

// std
#include <functional>

/**
 * @brief El formulario de las opciones de un widget, armado a partir de `widgets.json`.
 *
 * Cada tipo de opción tiene su editor: texto, casilla, número, lista de elecciones, varias elecciones, líneas, color, atajo y páginas. Los tipos que
 * dependen de integraciones que llegan en otras etapas (dispositivos, juegos de Steam, Home Assistant...) se editan como JSON.
 */
class OptionsForm : public QWidget
{
    Q_OBJECT

public:
    /// @brief Un id y el nombre que se muestra.
    using Entry = QPair<QString, QString>;

    explicit OptionsForm(QWidget *parent = nullptr);

    /// @brief Las opciones tal como están en el formulario.
    QJsonObject options() const;

    /// @brief Muestra las opciones de @p type con los valores @p options (lo que falta toma el valor por defecto). @p shortcuts y @p pages alimentan
    /// los editores de atajos y de páginas.
    void setWidget(const QString &type, const QJsonObject &options, const QList<Entry> &shortcuts, const QList<Entry> &pages);

signals:
    /// @brief El usuario cambió una opción.
    void edited();

private:
    /// @brief Una fila: la opción, su etiqueta y su editor.
    struct Row
    {
        WidgetCatalog::Option option;
        QWidget *label = nullptr;
        QWidget *editor = nullptr;
    };

    QFormLayout *form_;
    QList<Row> rows_;
    QJsonObject values_;

    void clear();
    QWidget *editor(const WidgetCatalog::Option &option, const QJsonValue &value, const QList<Entry> &shortcuts, const QList<Entry> &pages);
    void set(const QString &key, const QJsonValue &value);
    void updateRows();
};

#endif
