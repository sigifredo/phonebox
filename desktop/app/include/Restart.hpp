

#ifndef RESTART_HPP
#define RESTART_HPP

/**
 * @brief Reinicia el agente: arranca otra copia con `--restart`, que espera a que esta termine, y cierra esta.
 */
class Restart
{
public:
    Restart() = delete;

    static void now();
};

#endif
