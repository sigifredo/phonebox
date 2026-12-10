

#ifndef APPPATHS_HPP
#define APPPATHS_HPP

// qt
#include <QByteArray>
#include <QString>

/**
 * @brief Dónde guarda sus archivos el agente. Las carpetas son las del agente .NET, para que los ajustes y los emparejamientos pasen de uno a otro.
 */
class AppPaths
{
public:
    AppPaths() = delete;

    /// @brief Windows `%APPDATA%\PhoneBox`, Linux `~/.config/PhoneBox`, macOS `~/Library/Application Support/PhoneBox`. Con `--config`, la carpeta de ese archivo.
    static QString configDir();

    /// @brief `config.json`, o el archivo elegido con `--config`.
    static QString configPath();

    /// @brief Donde los scripts de instalación ponen el agente: `<localDir>/app`.
    static QString installDir();

    /// @brief Windows `%LOCALAPPDATA%\PhoneBox`, Linux `~/.local/share/PhoneBox`, macOS la misma carpeta que los ajustes.
    static QString localDir();

    /// @brief `agent.log`.
    static QString logPath();

    /// @brief `linux`, `windows` o `macos`.
    static QString os();

    /// @brief Deja el archivo legible solo por su dueño (0600). No hace nada en Windows, donde las carpetas del perfil ya son privadas.
    static void restrictToOwner(const QString &path);

    /// @brief Sufijo de los archivos de cada versión: `win-x64`, `linux-x64`, `osx-arm64`...
    static QString rid();

    /// @brief Usa otro archivo de ajustes. Todo lo que se guarda junto a `config.json` (certificado, `data.json`, imágenes) se mueve con él.
    static void setConfigPath(const QString &path);

    /// @brief Escribe un archivo que solo lee su dueño, reemplazando el anterior. false si no se pudo.
    static bool writePrivate(const QString &path, const QByteArray &data);
};

#endif
