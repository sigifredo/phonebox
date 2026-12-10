

#ifndef KEYSENDER_HPP
#define KEYSENDER_HPP

// qt
#include <QList>
#include <QString>
#include <QStringList>

// std
#include <functional>

/**
 * @brief Manda combinaciones de teclas y texto al equipo para los atajos y las macros: `ctrl+shift+m`, `win+d`, `f13`, `playpause`; varias combinaciones
 * separadas por comas se pulsan una tras otra.
 *
 * - Windows: `SendInput`.
 * - Linux: `xdotool` (X11), o `wtype` y luego `ydotool` (Wayland; KDE Plasma y GNOME necesitan `ydotool`).
 * - macOS: System Events con `osascript`, que pide el permiso de Accesibilidad.
 */
class KeySender
{
public:
    /// @brief Una combinación: modificadores y una tecla, con nombres normalizados (`ctrl`, `shift`, `alt`, `win`, `enter`, `f5`, `numpad3`...).
    using Combo = QStringList;

    /// @brief Para las pruebas: recibe lo que se mandaría en lugar de mandarlo.
    struct Sink
    {
        std::function<void(const QList<Combo> &)> keys;
        std::function<void(const QString &)> text;
    };

    KeySender() = delete;

    /// @brief Qué hacer cuando macOS rechaza mandar teclas. Texto fijo: el teléfono puede mostrarlo tal cual.
    static QString accessibilityHint();

    /// @brief true si @p key es un modificador (`ctrl`, `shift`, `alt`, `win`).
    static bool isModifier(const QString &key);

    static int macCode(const QString &key);

    /// @brief Normaliza un nombre de tecla (`Control` → `ctrl`, `cmd` → `win`, `Return` → `enter`, `KP_3` → `numpad3`...).
    static QString normalize(const QString &key);

    /// @brief Separa `Ctrl+Shift+M, Win+D` en combinaciones. Si no vale, @p error dice por qué.
    static QList<Combo> parse(const QString &spec, QString &error);

    /// @brief Pulsa las teclas de @p spec. Devuelve el motivo del fallo, o vacío.
    static QString sendKeys(const QString &spec);

    /// @brief Instala (o quita, con un `Sink` vacío) el desvío de pruebas.
    static void setSink(const Sink &sink);

    /// @brief Escribe @p text como si se tecleara. Devuelve el motivo del fallo, o vacío.
    static QString typeText(const QString &text);

    static int windowsVk(const QString &key);

    /// @brief El nombre de la tecla en xdotool, en macOS (código) o en Windows (código virtual); vacío o -1 si no existe.
    static QString xdotoolName(const QString &key);

private:
    static QString platformKeys(const QList<Combo> &combos);
    static QString platformText(const QString &text);
};

#endif
