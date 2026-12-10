

// own
#include <KeySender.hpp>

// qt
#include <QThread>

// system
#include <windows.h>

namespace
{
    INPUT keyInput(int vk, bool up, bool extended)
    {
        INPUT input = {};

        input.type = INPUT_KEYBOARD;
        input.ki.wVk = static_cast<WORD>(vk);
        input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC));
        input.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | (extended ? KEYEVENTF_EXTENDEDKEY : 0);

        return input;
    }

    /// @brief La tecla Enter del teclado numérico es VK_RETURN con la marca de extendida; la / del teclado numérico también.
    bool extended(const QString &key) { return key == QLatin1String("numpadenter") || key == QLatin1String("numpaddivide"); }
} // namespace

QString KeySender::platformKeys(const QList<Combo> &combos)
{
    for (const Combo &combo : combos)
    {
        QList<INPUT> inputs;

        // Se pulsan todas y se sueltan al revés. Los modificadores son los de la izquierda (VK_LSHIFT, no VK_SHIFT): las apps que leen la
        // entrada cruda, Discord entre ellas, no sabrían cuál Shift bajó.
        for (const QString &key : combo)
            inputs.append(keyInput(windowsVk(key), false, extended(key)));

        for (qsizetype i = combo.size() - 1; i >= 0; --i)
            inputs.append(keyInput(windowsVk(combo[i]), true, extended(combo[i])));

        if (SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT)) != static_cast<UINT>(inputs.size()))
            return QStringLiteral("Windows refused the keys (an app running as administrator blocks them)");

        if (combos.size() > 1)
            QThread::msleep(60);
    }

    return {};
}

QString KeySender::platformText(const QString &text)
{
    QList<INPUT> inputs;

    for (const QChar c : text)
    {
        for (const bool up : {false, true})
        {
            INPUT input = {};

            input.type = INPUT_KEYBOARD;
            input.ki.wScan = c.unicode();
            input.ki.dwFlags = KEYEVENTF_UNICODE | (up ? KEYEVENTF_KEYUP : 0);
            inputs.append(input);
        }
    }

    return SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT)) == static_cast<UINT>(inputs.size()) ? QString() : QStringLiteral("Windows refused the text");
}
