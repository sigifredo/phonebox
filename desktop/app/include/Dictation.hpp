

#ifndef DICTATION_HPP
#define DICTATION_HPP

// qt
#include <QString>
#include <QStringList>

class ConfigStore;

/**
 * @brief El widget Dictado: el texto que reconoce el teléfono se teclea en la app que tiene el foco, y su fila de teclas pulsa Enter, flechas y demás.
 *
 * Solo funciona si ese widget tiene «Escribir el texto en el equipo» (`control`) encendido.
 */
class Dictation
{
public:
    /// @brief El resultado de una petición: el código HTTP y, si falló, el motivo (sin el texto).
    struct Result
    {
        QString error;
        int status = 200;
    };

    Dictation() = delete;

    static constexpr int MaxChars = 1000;

    /// @brief Quita los caracteres de control y los espacios repetidos, y corta a @p MaxChars.
    static QString clean(const QString &text);

    /// @brief Los nombres de tecla de @p key y @p mods (`ctrl,shift`) como combinación (`ctrl+shift+enter`), o vacío si no vale.
    static QString combo(const QString &key, const QString &mods);

    /// @brief Pulsa una tecla de la fila del widget @p widget.
    static Result press(const ConfigStore &config, const QString &widget, const QString &key, const QString &mods);

    /// @brief Teclea @p text en el equipo.
    static Result type(const ConfigStore &config, const QString &widget, const QString &text);
};

#endif
