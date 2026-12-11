

#ifndef DESKTOPPROBES_HPP
#define DESKTOPPROBES_HPP

// qt
#include <QString>
#include <QStringList>

/**
 * @brief Lecturas del escritorio que usan las reglas: cuánto lleva el usuario sin tocar nada, qué app está delante y qué procesos corren.
 *
 * Cada lectura se guarda unos segundos: todas las reglas de una vuelta comparten la respuesta en vez de lanzar un programa cada una.
 * En Linux la inactividad y la app de delante salen de `xprintidle` y `xdotool`, que solo ven X11; en Wayland la inactividad es 0 («en el PC») y la
 * app de delante queda sin respuesta, así que esas reglas no se cumplen.
 */
class DesktopProbes
{
public:
    /// @brief El nombre de la app dueña de la ventana de delante, o vacío si no se sabe.
    QString frontApp();

    /// @brief Segundos sin tocar el teclado ni el ratón.
    double idleSeconds();

    /// @brief De `xprintidle` (milisegundos) a segundos; 0 si no es un número.
    static double parseIdle(const QString &output);

    /// @brief Los nombres de los procesos en marcha.
    QStringList processNames();

private:
    QString front_;
    qint64 frontAt_ = 0;
    double idle_ = 0;
    qint64 idleAt_ = 0;
    QStringList processes_;
    qint64 processesAt_ = 0;
};

#endif
