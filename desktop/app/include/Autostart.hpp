

#ifndef AUTOSTART_HPP
#define AUTOSTART_HPP

/**
 * @brief Iniciar el agente al abrir la sesión: un `.desktop` en Linux, un LaunchAgent en macOS y la clave `Run` del usuario en Windows.
 */
class Autostart
{
public:
    Autostart() = delete;

    static bool isEnabled();

    /// @brief Activa o desactiva el inicio con la sesión. false si no se pudo.
    static bool setEnabled(bool enabled);
};

#endif
