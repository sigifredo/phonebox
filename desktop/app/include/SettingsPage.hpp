

#ifndef SETTINGSPAGE_HPP
#define SETTINGSPAGE_HPP

// qt
#include <QJsonObject>
#include <QWidget>

/**
 * @brief Una sección de la ventana de ajustes. Edita su parte de una copia de los ajustes y avisa cuando cambia algo.
 */
class SettingsPage : public QWidget
{
    Q_OBJECT

public:
    using QWidget::QWidget;

    /// @brief Muestra los ajustes @p config (los lee del archivo, ya normalizados).
    virtual void load(const QJsonObject &config) = 0;

    /// @brief Escribe en @p config lo que esta sección edita, sin tocar el resto.
    virtual void store(QJsonObject &config) const = 0;

    /// @brief El nombre de la sección en la barra lateral.
    virtual QString title() const = 0;

signals:
    /// @brief El usuario cambió algo.
    void changed();
};

#endif
