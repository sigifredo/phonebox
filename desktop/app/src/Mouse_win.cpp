

// own
#include <Mouse.hpp>

// qt
#include <QtGlobal>

// Pendiente en este sistema: el ratón del trackpad solo funciona en Linux por ahora.
bool Mouse::platformButton(int button, bool down)
{
    Q_UNUSED(button)
    Q_UNUSED(down)

    return false;
}

bool Mouse::platformMove(int dx, int dy)
{
    Q_UNUSED(dx)
    Q_UNUSED(dy)

    return false;
}
