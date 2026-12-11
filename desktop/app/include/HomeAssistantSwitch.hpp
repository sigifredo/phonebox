

#ifndef HOMEASSISTANTSWITCH_HPP
#define HOMEASSISTANTSWITCH_HPP

// qt
#include <QString>

/**
 * @brief Enciende o apaga una entidad de Home Assistant (el enchufe inteligente de la protección de carga) con su API REST.
 */
class HomeAssistantSwitch
{
public:
    HomeAssistantSwitch() = delete;

    /// @brief La dirección del servicio de encender o apagar, o vacío si @p url no es una dirección HTTP o HTTPS absoluta.
    static QString serviceUrl(const QString &url, bool on);

    /// @brief Enciende (@p on) o apaga @p entity y espera la respuesta (hasta 8 s). Devuelve el error, o vacío si salió bien.
    static QString turn(const QString &url, const QString &token, const QString &entity, bool on);
};

#endif
