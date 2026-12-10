

#ifndef WIDGETCATALOG_HPP
#define WIDGETCATALOG_HPP

// qt
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QPair>
#include <QString>

/**
 * @brief Los widgets que existen y las plantillas de página, leídos de `widgets.json` y `templates.json` (embebidos).
 *
 * El teléfono y el agente comparten estos archivos: de ellos salen el tamaño de cada widget, sus opciones y sus valores por defecto.
 */
class WidgetCatalog
{
public:
    /// @brief Una opción de un widget.
    struct Option
    {
        QString key;
        QString label;
        QString type;
        QJsonValue defaultValue;
        QList<QPair<QString, QString>> choices;
        bool anyStep = false;
        double max = 0;
        double min = 0;
        bool hasMax = false;
        bool hasMin = false;
        double step = 1;
        QString section;
        QJsonObject labelWhen;
        QJsonObject showWhen;
    };

    /// @brief Un tipo de widget.
    struct Info
    {
        QString type;
        QString category;
        QString desc;
        int h = 1;
        QString icon;
        int minH = 1;
        int minW = 1;
        QString name;
        QList<Option> options;
        int w = 1;
    };

    WidgetCatalog() = delete;

    /// @brief Todos los widgets, en el orden del archivo.
    static const QList<Info> &all();

    /// @brief Las categorías, sin repetir y en el orden en que aparecen.
    static QStringList categories();

    /// @brief Los valores por defecto de las opciones de @p type: lo que lleva un widget recién puesto.
    static QJsonObject defaultOptions(const QString &type);

    /// @brief El widget de @p type, o `nullptr` si no existe.
    static const Info *find(const QString &type);

    /// @brief Si @p option se muestra con las opciones @p values (`showWhen`).
    static bool shown(const Option &option, const QJsonObject &values);

    /// @brief Las plantillas de página.
    static QJsonArray templates();
};

#endif
