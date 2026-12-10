

#ifndef SHORTCUTVALUES_HPP
#define SHORTCUTVALUES_HPP

// qt
#include <QJsonObject>
#include <QString>
#include <QStringList>

/**
 * @brief Un número que se manda al ejecutar un atajo (`POST /api/run/{id}?value=`), solo si sus ajustes dan un rango.
 *
 * El agente comprueba el número contra el rango y lo escribe él mismo, así que el texto que mandó el teléfono nunca llega a la línea de comandos:
 * un valor no puede añadir palabras, comillas, espacios ni un exponente.
 */
class ShortcutValues
{
public:
    ShortcutValues() = delete;

    /// @brief Máximo de valores por segundo para un mismo atajo.
    static constexpr int PerSecond = 4;

    /// @brief Los argumentos de un programa que recibe un valor, uno por entrada: el texto separado como lo hacen Windows y .NET, y el número en el
    /// lugar de cada `{value}` que va solo, o al final si no hay. Sin valor (@p value vacío), `{value}` se omite.
    static QStringList arguments(const QString &args, const QString &value);

    /// @brief true si el atajo puede recibir un valor: arranca un programa o abre una dirección; no es `builtin:*` ni de encendido/apagado.
    static bool canTake(const QJsonObject &shortcut);

    /// @brief Comprueba @p raw para @p shortcut. Devuelve el motivo del rechazo (con las palabras del agente, sin texto configurado), o vacío; en @p text queda el número.
    static QString check(const QJsonObject &shortcut, const QString &raw, QString &text);

    /// @brief true si @p args deja `{value}` pegado a otra palabra, a unas comillas o dentro de un argumento entrecomillado.
    static bool embedded(const QString &args);

    /// @brief true si @p text es una dirección con esquema (`https:`, `spotify:`, `ms-settings:`), no una ruta como `C:\...`.
    static bool isAddress(const QString &text);

    /// @brief true si @p args deja unas comillas abiertas.
    static bool openQuote(const QString &args);

    /// @brief Dónde va el número en la dirección o en los argumentos.
    static QString placeholder();

    /// @brief El programa que arranca un atajo con rango, con su ruta completa, o vacío si es una dirección, un documento o una carpeta.
    static QString program(const QString &cmd, const QString &cwd);

    /// @brief Toma un lugar para @p id: false si ya corrió @p PerSecond veces en el último segundo.
    static bool tryTake(const QString &id, qint64 nowMs);

    /// @brief Los argumentos de una dirección sin número: el texto con `{value}` quitado.
    static QString withoutPlaceholder(const QString &args);
};

#endif
