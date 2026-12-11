

#ifndef PANELWIDGETS_HPP
#define PANELWIDGETS_HPP

// qt
#include <QJsonObject>
#include <QString>

class ConfigStore;

/**
 * @brief Busca el widget de una página activa por la clave que manda el teléfono: `páginaId/widgetId`, o `páginaId/pilaId:hijoId` si está dentro de una pila.
 */
class PanelWidgets
{
public:
    PanelWidgets() = delete;

    /// @brief Las opciones del widget @p key si es de tipo @p type y está en una página activa (y, en una pila, activo); si no, `found` queda en false.
    static QJsonObject find(const ConfigStore &config, const QString &key, const QString &type, bool *found = nullptr);
};

#endif
