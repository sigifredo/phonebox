

#ifndef TRACKPAD_HPP
#define TRACKPAD_HPP

// qt
#include <QByteArray>
#include <QJsonObject>
#include <QString>

class ConfigStore;

/**
 * @brief Lo que manda el widget Trackpad del teléfono: mover el puntero, pulsar y desplazar.
 *
 * Solo hace caso si una página activa tiene un widget `trackpad` con «Controlar el equipo» encendido. Los mensajes son JSON (`{type, dx, dy, delta}`) y llegan por
 * WebSocket o, si no se pudo abrir, por POST.
 */
class Trackpad
{
public:
    Trackpad() = delete;

    static constexpr int MaxMovement = 500;
    static constexpr int MaxScroll = 1000;

    /// @brief true si un widget `trackpad` de una página activa tiene `control` encendido.
    static bool allowed(const ConfigStore &config);

    /// @brief Hace lo que dice @p message (`move`, `click`, `mousedown`/`down`, `mouseup`/`up`, `rightclick`, `scroll`, `hscroll`); lo demás se ignora.
    static void execute(const QJsonObject &message);

    /// @brief Interpreta un mensaje en JSON y lo ejecuta si @p config lo permite.
    static void process(const QByteArray &payload, const ConfigStore &config);

    /// @brief Suelta el botón si un arrastre se quedó pulsado (al cerrarse la conexión).
    static void release();
};

#endif
