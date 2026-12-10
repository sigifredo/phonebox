

#ifndef COMMANDLINE_HPP
#define COMMANDLINE_HPP

// qt
#include <QString>
#include <QStringList>

/**
 * @brief Las opciones del ejecutable, con el mismo contrato que el agente .NET (los instaladores y los scripts las usan).
 *
 * - `--port <n>`: puerto local (1024-65535; por defecto 8765).
 * - `--config <archivo>`: otro archivo de ajustes.
 * - `--print-install-dir [--write-ignored-usb <archivo>]`: imprime dónde instalan los scripts el agente y, con la segunda, escribe las series ignoradas.
 * - `--restart`: espera hasta 15 s a que termine la instancia anterior.
 */
class CommandLine
{
public:
    QString configPath;
    QString error;
    bool printInstallDir = false;
    int port = 8765;
    bool restart = false;
    QString writeIgnoredUsb;

    /// @brief Lee @p arguments (con el nombre del programa en la posición 0). Si algo no vale, `error` lo explica.
    static CommandLine parse(const QStringList &arguments);
};

#endif
