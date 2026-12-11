

#ifndef MOUSE_HPP
#define MOUSE_HPP

// qt
#include <QString>

// std
#include <functional>

/**
 * @brief El ratón del equipo, para el widget Trackpad del teléfono: mover, pulsar y desplazar.
 *
 * El movimiento es relativo y el desplazamiento acumula la rueda en pasos de 120, como la rueda de Windows. La implementación de cada sistema pulsa de verdad; un
 * `Sink` desvía las llamadas a las pruebas.
 */
class Mouse
{
public:
    /// @brief Para las pruebas: recibe `move`, `down`, `up`, `click`, `rightclick`, `scroll` o `hscroll` con sus números.
    using Sink = std::function<void(const QString &, int, int)>;

    Mouse() = delete;

    static constexpr int Left = 1;
    static constexpr int Notch = 120;
    static constexpr int Right = 3;

    /// @brief Un clic izquierdo.
    static bool click();

    /// @brief Pulsa el botón izquierdo y lo deja pulsado (arrastrar).
    static bool down();

    /// @brief Desplazamiento horizontal: positivo a la derecha.
    static bool hscroll(int delta);

    /// @brief Mueve el puntero @p dx, @p dy píxeles.
    static bool move(int dx, int dy);

    /// @name Lo que implementa cada sistema
    /// @{
    /// @brief Pulsa (@p down) o suelta un botón: 1 izquierdo, 3 derecho, 4 y 5 rueda vertical (arriba y abajo), 6 y 7 rueda horizontal (izquierda y derecha).
    static bool platformButton(int button, bool down);

    /// @brief Mueve el puntero de forma relativa.
    static bool platformMove(int dx, int dy);

    static bool rightClick();

    /// @brief Desplazamiento vertical: positivo hacia arriba.
    static bool scroll(int delta);

    /// @brief Instala (o quita, con uno vacío) el desvío de pruebas.
    static void setSink(const Sink &sink);

    /// @brief Suelta el botón izquierdo.
    static bool up();
    /// @}
};

#endif
