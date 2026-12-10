

// own
#include <LooseJson.hpp>

QByteArray LooseJson::clean(const QByteArray &text)
{
    QByteArray out;
    out.reserve(text.size());

    const qsizetype size = text.size();
    bool inString = false;

    for (qsizetype i = 0; i < size; ++i)
    {
        const char c = text[i];

        if (inString)
        {
            out.append(c);

            if (c == '\\' && i + 1 < size)
                out.append(text[++i]);
            else if (c == '"')
                inString = false;

            continue;
        }

        if (c == '"')
        {
            inString = true;
            out.append(c);
        }
        else if (c == '/' && i + 1 < size && text[i + 1] == '/')
        {
            while (i < size && text[i] != '\n')
                ++i;

            out.append('\n');
        }
        else if (c == '/' && i + 1 < size && text[i + 1] == '*')
        {
            i += 2;

            while (i + 1 < size && !(text[i] == '*' && text[i + 1] == '/'))
                ++i;

            ++i;
        }
        else if (c == '}' || c == ']')
        {
            // Una coma (y los espacios que la siguen) justo antes del cierre sobra.
            qsizetype end = out.size() - 1;

            while (end >= 0 && (out[end] == ' ' || out[end] == '\t' || out[end] == '\r' || out[end] == '\n'))
                --end;

            if (end >= 0 && out[end] == ',')
                out.remove(end, 1);

            out.append(c);
        }
        else
        {
            out.append(c);
        }
    }

    return out;
}

QJsonDocument LooseJson::parse(const QByteArray &text, QJsonParseError *error)
{
    QByteArray body = text;

    if (body.startsWith("\xEF\xBB\xBF"))
        body.remove(0, 3);

    return QJsonDocument::fromJson(clean(body), error);
}
