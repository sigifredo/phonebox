

#ifndef CURSORHOOK_HPP
#define CURSORHOOK_HPP

// own
#include <ClaudeHook.hpp>

/**
 * @brief Los ganchos `beforeShellExecution` y `beforeMCPExecution` de Cursor, en `~/.cursor/hooks.json`: la misma decisión del teléfono con la forma de
 * respuesta de Cursor.
 */
class CursorHook
{
public:
    CursorHook() = delete;

    static constexpr const char *Endpoint = "/api/hooks/cursor/permission";

    /// @brief Pone o quita los ganchos en @p path. Devuelve el error, o vacío.
    static QString configure(bool install, int port, int timeoutSec, const QString &path);

    static QString handle(const QJsonObject &input, const ClaudeHook::Settings &settings, ClaudeHook::Environment &environment, ClaudeHook::Output output);
    static QString hooksPath();

    /// @brief true si los dos eventos tienen nuestro gancho.
    static bool installed(const QString &path);

    /// @brief true si alguno lo tiene (uno dejado a mano sigue preguntando al teléfono).
    static bool installedAny(const QString &path);

    /// @brief La respuesta a Cursor para una decisión (vacía si no hubo ninguna).
    static QJsonObject output(const QString &decision);

    /// @brief La solicitud de Cursor en el formato de `PermissionRequest`, o vacía si no es una que se pregunte.
    static QJsonObject toPermissionRequest(const QJsonObject &input);
};

#endif
