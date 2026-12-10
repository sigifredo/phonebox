

#ifndef TOOLRUNNER_HPP
#define TOOLRUNNER_HPP

// qt
#include <QByteArray>
#include <QString>
#include <QStringList>

/**
 * @brief Ejecuta un programa del sistema (`wpctl`, `playerctl`, `osascript`...) y espera su resultado un rato corto.
 *
 * Los argumentos van como lista, sin shell: nada de lo que llega del teléfono se interpreta como comando.
 */
class ToolRunner
{
public:
    ToolRunner() = delete;

    /// @brief Ejecuta @p program con @p args. true si terminó con código 0 dentro de @p timeoutMs; la salida queda en @p output.
    static bool run(const QString &program, const QStringList &args, QByteArray *output = nullptr, int timeoutMs = 1500);
};

#endif
