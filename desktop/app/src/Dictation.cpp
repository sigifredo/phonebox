

// own
#include <ConfigStore.hpp>
#include <Dictation.hpp>
#include <KeySender.hpp>
#include <PanelWidgets.hpp>

// qt
#include <QSet>

namespace
{
    const QString TypeName = QStringLiteral("dictate");

    Dictation::Result off() { return {QStringLiteral("typing is off: turn on \"Type the text on the computer\" in the dictation widget's settings"), 403}; }
} // namespace

QString Dictation::clean(const QString &text)
{
    QString line;

    for (const QChar ch : text)
        line += (ch.category() == QChar::Other_Control || ch == QChar(0x2028) || ch == QChar(0x2029)) ? QLatin1Char(' ') : ch;

    line = line.split(QLatin1Char(' '), Qt::SkipEmptyParts).join(QLatin1Char(' '));

    return line.size() > MaxChars ? line.left(MaxChars) : line;
}

QString Dictation::combo(const QString &key, const QString &mods)
{
    static const QSet<QString> keys{QStringLiteral("enter"), QStringLiteral("backspace"), QStringLiteral("esc"), QStringLiteral("tab"), QStringLiteral("up"), QStringLiteral("down"), QStringLiteral("left"), QStringLiteral("right")};
    static const QSet<QString> allowed{QStringLiteral("ctrl"), QStringLiteral("alt"), QStringLiteral("shift")};

    if (!keys.contains(key))
        return {};

    const QStringList held = mods.split(QLatin1Char(','), Qt::SkipEmptyParts);

    for (const QString &mod : held)
        if (!allowed.contains(mod.trimmed()))
            return {};

    if (QSet<QString>(held.begin(), held.end()).size() != held.size())
        return {};

    QStringList parts = held;

    parts.append(key);

    return parts.join(QLatin1Char('+'));
}

Dictation::Result Dictation::press(const ConfigStore &config, const QString &widget, const QString &key, const QString &mods)
{
    bool found = false;
    const QJsonObject options = PanelWidgets::find(config, widget, TypeName, &found);

    if (!found || !options.value(QStringLiteral("control")).toBool())
        return off();

    const QString spec = combo(key, mods);

    if (spec.isEmpty())
        return {QStringLiteral("not a key the dictation widget can press"), 400};

    return KeySender::sendKeys(spec).isEmpty() ? Result{} : Result{QStringLiteral("the computer refused the key"), 500};
}

Dictation::Result Dictation::type(const ConfigStore &config, const QString &widget, const QString &text)
{
    bool found = false;
    const QJsonObject options = PanelWidgets::find(config, widget, TypeName, &found);

    if (!found || !options.value(QStringLiteral("control")).toBool())
        return off();

    // El teléfono se queda en MaxChars: el doble ya es otra cosa.
    if (text.size() > MaxChars * 2)
        return {QStringLiteral("the text is too long"), 413};

    const QString line = clean(text);

    if (line.isEmpty())
        return {QStringLiteral("nothing to type"), 400};

    const bool enter = options.value(QStringLiteral("enter")).toBool();

    // Un espacio al final evita que el dictado siguiente se pegue a este.
    if (!KeySender::typeText(enter ? line : line + QLatin1Char(' ')).isEmpty())
        return {QStringLiteral("the computer refused the typing"), 500};

    if (enter && !KeySender::sendKeys(QStringLiteral("enter")).isEmpty())
        return {QStringLiteral("the computer refused the Enter key"), 500};

    return {};
}
