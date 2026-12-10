

// own
#include <Shortcuts.hpp>
#include <ShortcutValues.hpp>

// qt
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QStandardPaths>

namespace
{
    constexpr qint64 Scale = 1000000;
    constexpr double Limit = 1e12;
    constexpr int SweepAbove = 32;

    QHash<QString, QList<qint64>> runs;
    QMutex runsLock;

    bool gap(QChar c) { return c == QLatin1Char(' ') || c == QLatin1Char('\t'); }

    struct Range
    {
        qint64 min = 0;
        qint64 max = 100 * Scale;
        qint64 step = Scale;
    };

    qint64 micros(double value) { return static_cast<qint64>(std::llround(std::clamp(value, -Limit, Limit) * Scale)); }

    /// @brief El rango de @p shortcut: acotado, ordenado y con paso mínimo de una millonésima.
    Range rangeOf(const QJsonObject &shortcut)
    {
        const QJsonObject value = shortcut.value(QStringLiteral("value")).toObject();
        Range range;

        range.min = micros(value.value(QStringLiteral("min")).toDouble(0));
        range.max = micros(value.value(QStringLiteral("max")).toDouble(100));

        if (range.max < range.min)
            std::swap(range.min, range.max);

        const double step = value.value(QStringLiteral("step")).toDouble(1);

        range.step = step > 0 && std::isfinite(step) ? std::max<qint64>(1, micros(step)) : Scale;

        return range;
    }

    /// @brief El número como lo escribe el agente: sin exponente ni ceros de más.
    QString textOf(qint64 scaled)
    {
        if (scaled == 0)
            return QStringLiteral("0");

        const bool negative = scaled < 0;
        const qint64 abs = negative ? -scaled : scaled;
        QString whole = QString::number(abs / Scale);
        QString fraction = QStringLiteral("%1").arg(abs % Scale, 6, 10, QLatin1Char('0'));

        while (fraction.endsWith(QLatin1Char('0')))
            fraction.chop(1);

        return (negative ? QStringLiteral("-") : QString()) + whole + (fraction.isEmpty() ? QString() : QStringLiteral(".") + fraction);
    }

    struct Scan
    {
        bool embedded = false;
        bool open = false;
    };

    Scan scan(const QString &args)
    {
        const QString ph = ShortcutValues::placeholder();
        bool quoted = false;

        for (qsizetype i = 0; i < args.size(); ++i)
        {
            if (args[i] == QLatin1Char('"'))
            {
                int slashes = 0;

                for (qsizetype j = i - 1; j >= 0 && args[j] == QLatin1Char('\\'); --j)
                    ++slashes;

                if (slashes % 2 == 0)
                    quoted = !quoted;
            }
            else if (args.mid(i, ph.size()) == ph)
            {
                const qsizetype end = i + ph.size();

                if (quoted || (i > 0 && !gap(args[i - 1])) || (end < args.size() && !gap(args[end])))
                    return {true, quoted};

                i = end - 1;
            }
        }

        return {false, quoted};
    }

    struct Piece
    {
        QString text;
        bool placeholder = false;
    };

    /// @brief Separa una línea de comandos como Windows y .NET: espacios y tabuladores fuera de comillas; `""` dentro de comillas es una comilla; 2n barras
    /// antes de una comilla dan n barras, 2n+1 dan n y una comilla. Un argumento es el marcador solo si es exactamente `{value}` sin comillas.
    QList<Piece> split(const QString &args)
    {
        QList<Piece> list;
        QString current;
        bool quoted = false;
        bool any = false;
        bool hadQuote = false;

        const auto done = [&]
        {
            list.append({current, current == ShortcutValues::placeholder() && !hadQuote});
            current.clear();
            any = hadQuote = false;
        };

        for (qsizetype i = 0; i < args.size(); ++i)
        {
            const QChar c = args[i];

            if (c == QLatin1Char('\\'))
            {
                qsizetype n = 0;

                while (i + n < args.size() && args[i + n] == QLatin1Char('\\'))
                    ++n;

                if (i + n < args.size() && args[i + n] == QLatin1Char('"'))
                {
                    current.append(QString(static_cast<qsizetype>(n / 2), QLatin1Char('\\')));
                    i += n; // en la comilla

                    if (n % 2 == 1)
                        current.append(QLatin1Char('"'));
                    else if (quoted && i + 1 < args.size() && args[i + 1] == QLatin1Char('"'))
                    {
                        current.append(QLatin1Char('"'));
                        ++i;
                    }
                    else
                        quoted = !quoted;

                    hadQuote = true;
                }
                else
                {
                    current.append(QString(n, QLatin1Char('\\')));
                    i += n - 1;
                }

                any = true;
            }
            else if (c == QLatin1Char('"'))
            {
                if (quoted && i + 1 < args.size() && args[i + 1] == QLatin1Char('"'))
                {
                    current.append(QLatin1Char('"'));
                    ++i;
                }
                else
                    quoted = !quoted;

                hadQuote = any = true;
            }
            else if (!quoted && gap(c))
            {
                if (any)
                    done();
            }
            else
            {
                current.append(c);
                any = true;
            }
        }

        if (any)
            done();

        return list;
    }
} // namespace

QStringList ShortcutValues::arguments(const QString &args, const QString &value)
{
    // Unas comillas abiertas importan solo si se añade un número: caería dentro del argumento entrecomillado.
    if (embedded(args) || (!value.isEmpty() && openQuote(args)))
        return {};

    QStringList list;
    bool placed = false;

    for (const Piece &piece : split(args))
    {
        if (piece.placeholder)
        {
            placed = true;

            if (!value.isEmpty())
                list.append(value);
        }
        else
            list.append(piece.text);
    }

    if (!placed && !value.isEmpty())
        list.append(value);

    return list;
}

bool ShortcutValues::canTake(const QJsonObject &shortcut)
{
    const QString cmd = shortcut.value(QStringLiteral("cmd")).toString();

    return !shortcut.value(QStringLiteral("toggle")).toBool() && !cmd.trimmed().isEmpty() && !cmd.trimmed().startsWith(QStringLiteral("builtin:"), Qt::CaseInsensitive);
}

QString ShortcutValues::check(const QJsonObject &shortcut, const QString &raw, QString &text)
{
    text.clear();

    if (!shortcut.value(QStringLiteral("value")).isObject() || !canTake(shortcut))
        return QStringLiteral("This shortcut takes no value. Only a key that starts a program or opens an address, with a value range in its settings, takes one.");

    const QString cmd = shortcut.value(QStringLiteral("cmd")).toString();
    const QString args = shortcut.value(QStringLiteral("args")).toString();
    const QString ph = placeholder();

    // Un programa recibe el número como un argumento propio; una dirección o un archivo se abre por el sistema, que no pasa argumentos,
    // así que ahí el número solo puede ir en lugar de {value} en la propia dirección.
    if (!program(cmd, shortcut.value(QStringLiteral("cwd")).toString()).isEmpty())
    {
        if (cmd.contains(ph))
            return QStringLiteral("%1 goes in the arguments of a program, not in its name.").arg(ph);

        if (embedded(args))
            return QStringLiteral("In this shortcut's arguments, %1 must be an unquoted argument of its own, with a space or a tab between it and the next argument.").arg(ph);

        if (openQuote(args))
            return QStringLiteral("This shortcut's arguments leave a quote open, so the number would not be an argument of its own.");
    }
    else if (isAddress(cmd))
    {
        if (!cmd.contains(ph))
            return QStringLiteral("This shortcut opens an address, which takes no arguments. Put %1 in the address to send it the number.").arg(ph);
    }
    else
        return QStringLiteral("This shortcut takes a number only when it starts a program found on this computer, or opens an address with %1 in it.").arg(ph);

    // Dígitos con un menos y una parte decimal opcionales: sin "+", exponente, espacios, separadores de miles, "NaN" ni "Infinity".
    static const QRegularExpression plain(QStringLiteral("^(-?)([0-9]{1,15})(?:\\.([0-9]{1,12}))?$"));
    const QRegularExpressionMatch match = plain.match(raw);

    if (!match.hasMatch())
        return QStringLiteral("The value must be a plain number, such as 37 or -2.5.");

    const Range range = rangeOf(shortcut);
    const QString whole = match.captured(2);
    QString fraction = match.captured(3);

    // Un valor de más de doce cifras enteras no cabe en ningún rango (los límites están en ±1e12).
    if (whole.size() > 13)
        return QStringLiteral("The value must be from %1 to %2.").arg(textOf(range.min), textOf(range.max));

    while (fraction.endsWith(QLatin1Char('0')))
        fraction.chop(1);

    qint64 scaled = whole.toLongLong() * Scale;
    const bool tooFine = fraction.size() > 6;

    scaled += fraction.left(6).leftJustified(6, QLatin1Char('0')).toLongLong();

    if (match.captured(1) == QLatin1String("-"))
        scaled = -scaled;

    if (scaled < range.min || scaled > range.max)
        return QStringLiteral("The value must be from %1 to %2.").arg(textOf(range.min), textOf(range.max));

    if (tooFine || (scaled - range.min) % range.step != 0)
        return QStringLiteral("The value must be %1 plus a multiple of %2.").arg(textOf(range.min), textOf(range.step));

    text = textOf(scaled);

    return {};
}

bool ShortcutValues::embedded(const QString &args) { return scan(args).embedded; }

bool ShortcutValues::isAddress(const QString &text)
{
    static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]+:"));

    return scheme.match(text).hasMatch() && !text.startsWith(QStringLiteral("shell:"), Qt::CaseInsensitive);
}

bool ShortcutValues::openQuote(const QString &args) { return scan(args).open; }

QString ShortcutValues::placeholder() { return QStringLiteral("{value}"); }

QString ShortcutValues::program(const QString &cmd, const QString &cwd)
{
    // Sin recortar: un espacio al final puede ser parte del nombre de un archivo, y se ejecuta lo que está escrito.
    QString c = Shortcuts::expandHome(cmd);

    if (c.trimmed().isEmpty() || isAddress(c))
        return {};

    const bool hasDir = c.contains(QLatin1Char('/')) || c.contains(QDir::separator());

    if (hasDir && !QFileInfo(c).isAbsolute() && !cwd.isEmpty())
        c = QDir(Shortcuts::expandHome(cwd)).filePath(c);

    if (hasDir || QFileInfo(c).isAbsolute())
    {
        const QFileInfo info(c);

        return info.isFile() && info.isExecutable() ? info.absoluteFilePath() : QString();
    }

    return QStandardPaths::findExecutable(c);
}

bool ShortcutValues::tryTake(const QString &id, qint64 nowMs)
{
    QMutexLocker locker(&runsLock);

    // Los atajos quietos desde hace un segundo se sueltan cuando hay muchos, para que no se acumulen ids de atajos renombrados o borrados.
    if (runs.size() > SweepAbove)
    {
        for (auto it = runs.begin(); it != runs.end();)
        {
            if (it->isEmpty() || nowMs - it->last() >= 1000)
                it = runs.erase(it);
            else
                ++it;
        }
    }

    QList<qint64> &times = runs[id];

    while (!times.isEmpty() && nowMs - times.first() >= 1000)
        times.removeFirst();

    if (times.size() >= PerSecond)
        return false;

    times.append(nowMs);

    return true;
}

QString ShortcutValues::withoutPlaceholder(const QString &args)
{
    if (!args.contains(placeholder()))
        return args;

    QString text = args;

    text.remove(placeholder());
    text = text.trimmed();

    return text;
}
