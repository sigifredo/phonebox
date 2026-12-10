

#ifndef SHORTCUTS_HPP
#define SHORTCUTS_HPP

// qt
#include <QJsonObject>
#include <QString>

/**
 * @brief Ejecuta los atajos de `config.json`. El teléfono solo manda el id del atajo, nunca un comando.
 *
 * Un atajo abre un programa, una dirección o un archivo. Los de tipo encendido/apagado recuerdan su estado.
 * Los comandos `builtin:*` (teclas, macros, volumen...) llegan en etapas posteriores y por ahora responden que no están disponibles.
 */
class Shortcuts
{
public:
    Shortcuts() = delete;

    /// @brief Cambia `~` por la carpeta personal, al principio del texto o tras un espacio.
    static QString expandHome(const QString &text);

    /// @brief Ejecuta el atajo @p id de @p config. Con @p hold ejecuta su pulsación larga. @p value es un número ya comprobado por `ShortcutValues::check`. Devuelve el motivo del fallo, o vacío si salió bien.
    static QString run(const QJsonObject &config, const QString &id, bool hold = false, const QString &value = {});

    /// @brief Estado de los atajos de encendido/apagado que se conoce (`id` → encendido), para el teléfono.
    static QJsonObject states(const QJsonObject &config);

private:
    static QString execute(const QJsonObject &shortcut, const QString &value = {});
};

#endif
