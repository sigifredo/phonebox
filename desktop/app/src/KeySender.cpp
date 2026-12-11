

// own
#include <KeySender.hpp>

// qt
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QThread>

namespace
{
    /// @brief Código virtual de Windows, nombre en xdotool y código de macOS (-1: no existe) de una tecla con nombre.
    struct Special
    {
        int vk;
        const char *x;
        int mac;
    };

    const QHash<QString, Special> &specials()
    {
        static const QHash<QString, Special> table{
            {"enter", {0x0D, "Return", 36}}, {"tab", {0x09, "Tab", 48}}, {"esc", {0x1B, "Escape", 53}}, {"space", {0x20, "space", 49}},
            {"backspace", {0x08, "BackSpace", 51}}, {"delete", {0x2E, "Delete", 117}}, {"insert", {0x2D, "Insert", 114}},
            {"home", {0x24, "Home", 115}}, {"end", {0x23, "End", 119}}, {"pageup", {0x21, "Prior", 116}}, {"pagedown", {0x22, "Next", 121}},
            {"up", {0x26, "Up", 126}}, {"down", {0x28, "Down", 125}}, {"left", {0x25, "Left", 123}}, {"right", {0x27, "Right", 124}},
            {"printscreen", {0x2C, "Print", 105}}, {"minus", {0xBD, "minus", 27}}, {"equals", {0xBB, "equal", 24}},
            {"comma", {0xBC, "comma", 43}}, {"period", {0xBE, "period", 47}}, {"slash", {0xBF, "slash", 44}}, {"semicolon", {0xBA, "semicolon", 41}},
            {"bracketleft", {0xDB, "bracketleft", 33}}, {"bracketright", {0xDD, "bracketright", 30}},
            {"playpause", {0xB3, "XF86AudioPlay", -1}}, {"nexttrack", {0xB0, "XF86AudioNext", -1}}, {"prevtrack", {0xB1, "XF86AudioPrev", -1}},
            {"mute", {0xAD, "XF86AudioMute", -1}}, {"volumeup", {0xAF, "XF86AudioRaiseVolume", -1}}, {"volumedown", {0xAE, "XF86AudioLowerVolume", -1}},
            // El teclado numérico, con sus propias teclas: un atajo ligado a Numpad3 (Discord, juegos) las reconoce.
            {"numpad0", {0x60, "KP_0", 82}}, {"numpad1", {0x61, "KP_1", 83}}, {"numpad2", {0x62, "KP_2", 84}}, {"numpad3", {0x63, "KP_3", 85}},
            {"numpad4", {0x64, "KP_4", 86}}, {"numpad5", {0x65, "KP_5", 87}}, {"numpad6", {0x66, "KP_6", 88}}, {"numpad7", {0x67, "KP_7", 89}},
            {"numpad8", {0x68, "KP_8", 91}}, {"numpad9", {0x69, "KP_9", 92}},
            {"numpadmultiply", {0x6A, "KP_Multiply", 67}}, {"numpadadd", {0x6B, "KP_Add", 69}}, {"numpadsubtract", {0x6D, "KP_Subtract", 78}},
            {"numpaddecimal", {0x6E, "KP_Decimal", 65}}, {"numpaddivide", {0x6F, "KP_Divide", 75}}, {"numpadenter", {0x0D, "KP_Enter", 76}},
        };

        return table;
    }

    /// @brief El teclado numérico con los nombres que usan otras herramientas: numpad3, num3, kp3, KP_3, numpad_3, numpadadd, kpplus...
    /// `numpad+` no se puede escribir porque `+` une las teclas de una combinación.
    QString numpad(const QString &key)
    {
        static const QStringList prefixes{"numpad_", "numpad", "num_", "num", "kp_", "kp"};

        for (const QString &prefix : prefixes)
        {
            if (!key.startsWith(prefix))
                continue;

            const QString rest = key.mid(prefix.size());

            if (rest.size() == 1 && rest[0] >= QLatin1Char('0') && rest[0] <= QLatin1Char('9'))
                return QStringLiteral("numpad") + rest;

            static const QHash<QString, QString> names{
                {"enter", "enter"}, {"return", "enter"}, {"add", "add"}, {"plus", "add"}, {"subtract", "subtract"}, {"sub", "subtract"}, {"minus", "subtract"},
                {"multiply", "multiply"}, {"mul", "multiply"}, {"times", "multiply"}, {"*", "multiply"}, {"divide", "divide"}, {"div", "divide"}, {"slash", "divide"}, {"/", "divide"},
                {"decimal", "decimal"}, {"dec", "decimal"}, {"period", "decimal"}, {"dot", "decimal"}, {".", "decimal"}, {"comma", "decimal"}, {"separator", "decimal"},
            };

            return names.contains(rest) ? QStringLiteral("numpad") + names.value(rest) : QString();
        }

        return {};
    }

    bool isKnown(const QString &key)
    {
        if (key.size() == 1 && key[0].unicode() < 128 && key[0].isLetterOrNumber())
            return true;

        if (specials().contains(key))
            return true;

        static const QRegularExpression fn(QStringLiteral("^f([1-9]|1[0-9]|2[0-4])$"));

        return fn.match(key).hasMatch();
    }

    QMutex sinkLock;
    KeySender::Sink sink;
} // namespace

QString KeySender::accessibilityHint()
{
    return QStringLiteral("macOS refused: allow phonebox-server in System Settings › Privacy & Security › Accessibility. If it is already listed, remove it there with − and add it again");
}

bool KeySender::isModifier(const QString &key) { return key == QLatin1String("ctrl") || key == QLatin1String("shift") || key == QLatin1String("alt") || key == QLatin1String("win"); }

int KeySender::macCode(const QString &key) { return specials().contains(key) ? specials().value(key).mac : -1; }

QString KeySender::normalize(const QString &input)
{
    const QString k = input.trimmed().toLower();
    const QString pad = numpad(k);

    if (!pad.isEmpty())
        return pad;

    static const QHash<QString, QString> aliases{
        {"control", "ctrl"}, {"ctl", "ctrl"}, {"cmd", "win"}, {"command", "win"}, {"super", "win"}, {"meta", "win"}, {"windows", "win"}, {"⌘", "win"},
        {"option", "alt"}, {"opt", "alt"}, {"⌥", "alt"}, {"return", "enter"}, {"escape", "esc"}, {"del", "delete"}, {"bksp", "backspace"},
        {"pgup", "pageup"}, {"pgdn", "pagedown"}, {"pagedn", "pagedown"}, {"prtsc", "printscreen"}, {"print", "printscreen"},
        {"play", "playpause"}, {"pause", "playpause"}, {"play/pause", "playpause"}, {"next", "nexttrack"}, {"prev", "prevtrack"}, {"previous", "prevtrack"},
        {"volup", "volumeup"}, {"[", "bracketleft"}, {"openbracket", "bracketleft"}, {"]", "bracketright"}, {"closebracket", "bracketright"}, {"voldown", "volumedown"},
    };

    return aliases.value(k, k);
}

QList<KeySender::Combo> KeySender::parse(const QString &spec, QString &error)
{
    QList<Combo> combos;

    error.clear();

    for (const QString &rawPart : spec.split(QLatin1Char(','), Qt::SkipEmptyParts))
    {
        const QString part = rawPart.trimmed();

        if (part.isEmpty())
            continue;

        Combo keys;

        for (const QString &rawKey : part.split(QLatin1Char('+'), Qt::SkipEmptyParts))
            if (!rawKey.trimmed().isEmpty())
                keys.append(normalize(rawKey));

        if (keys.isEmpty())
            continue;

        int plain = 0;

        for (const QString &key : keys)
            plain += isModifier(key) ? 0 : 1;

        if (plain > 1)
        {
            error = QStringLiteral("\"%1\" has more than one key besides Ctrl / Shift / Alt / Win").arg(part);

            return {};
        }

        for (const QString &key : keys)
        {
            if (!isModifier(key) && !isKnown(key))
            {
                error = QStringLiteral("unknown key \"%1\"").arg(key);

                return {};
            }
        }

        combos.append(keys);
    }

    if (combos.isEmpty())
        error = QStringLiteral("no keys given");

    return combos;
}

QString KeySender::sendKeys(const QString &spec)
{
    QString error;
    const QList<Combo> combos = parse(spec, error);

    if (!error.isEmpty())
        return error;

    {
        QMutexLocker locker(&sinkLock);

        if (sink.keys)
        {
            sink.keys(combos);

            return {};
        }
    }

    return platformKeys(combos);
}

void KeySender::setSink(const Sink &value)
{
    QMutexLocker locker(&sinkLock);

    sink = value;
}

QString KeySender::typeText(const QString &text)
{
    if (text.isEmpty())
        return {};

    {
        QMutexLocker locker(&sinkLock);

        if (sink.text)
        {
            sink.text(text);

            return {};
        }
    }

    return platformText(text);
}

int KeySender::windowsVk(const QString &key)
{
    if (key == QLatin1String("ctrl"))
        return 0xA2;
    if (key == QLatin1String("shift"))
        return 0xA0;
    if (key == QLatin1String("alt"))
        return 0xA4;
    if (key == QLatin1String("win"))
        return 0x5B;

    if (specials().contains(key))
        return specials().value(key).vk;

    if (key.size() > 1 && key[0] == QLatin1Char('f'))
        return 0x70 + key.mid(1).toInt() - 1;

    return key.isEmpty() ? 0 : key.toUpper()[0].unicode();
}

QString KeySender::xdotoolName(const QString &key)
{
    if (key == QLatin1String("ctrl") || key == QLatin1String("shift") || key == QLatin1String("alt"))
        return key;

    if (key == QLatin1String("win"))
        return QStringLiteral("super");

    if (specials().contains(key))
        return QString::fromLatin1(specials().value(key).x);

    // F1 a F24 y las letras y los dígitos se llaman igual (F5, a, 7).
    if (key.size() > 1 && key[0] == QLatin1Char('f'))
        return QStringLiteral("F") + key.mid(1);

    return key;
}
