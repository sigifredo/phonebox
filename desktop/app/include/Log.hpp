

#ifndef LOG_HPP
#define LOG_HPP

/**
 * @brief El registro del agente: instala un manejador de mensajes de Qt que escribe en la consola y en `agent.log`.
 *
 * Cada `.cpp` define `CLASS_NAME` y los macros `PHONEBOX_INFO()` y `PHONEBOX_WARNING()` con el prefijo de su clase, y el
 * manejador agrega la hora y el nivel. La línea `phone USB port N` la lee `tools/smoke-agent.py`.
 */
class Log
{
public:
    Log() = delete;

    /// @brief Abre `agent.log` (uno de más de 5 MB pasa a `agent.log.old`) e instala el manejador de mensajes.
    static void open();
};

#endif
