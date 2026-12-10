

#ifndef BATTERYLIST_HPP
#define BATTERYLIST_HPP

// qt
#include <QJsonArray>
#include <QString>

/**
 * @brief La carga de los dispositivos inalámbricos (auriculares, ratón, teclado, mando...) y de la batería del portátil.
 *
 * Linux lee `/sys/class/power_supply`, donde el kernel (y UPower, `hid-battery`) publican la carga de los dispositivos. macOS y Windows todavía no.
 */
class BatteryList
{
public:
    BatteryList() = delete;

    /// @brief El tipo para el icono (`headphones`, `mouse`, `keyboard`, `controller`, `laptop` u `other`) según el nombre.
    static QString kindOf(const QString &name);

    /// @brief `{name, level, kind, charging}` de cada dispositivo, el portátil al final.
    static QJsonArray read();
};

#endif
