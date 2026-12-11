

// own
#include <OneTimeCode.hpp>

// qt
#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace
{
    /// @brief Lo más lejos, en caracteres, que puede estar el código de su palabra clave.
    constexpr int MaxGap = 30;

    const QString Months = QStringLiteral(
        "jan(?:uary)?|feb(?:ruary)?|mar(?:ch)?|apr(?:il)?|may|june?|july?|aug(?:ust)?|sept?(?:ember)?|oct(?:ober)?|nov(?:ember)?|dec(?:ember)?"
        "|ιαν(?:ουαριο[υσ])?|φεβ(?:ρουαριο[υσ])?|μαρ(?:τιο[υσ])?|απρ(?:ιλιο[υσ])?|μαι(?:ο[υσ])?|ιουν(?:ιο[υσ])?|ιουλ(?:ιο[υσ])?"
        "|αυγ(?:ουστο[υσ])?|σεπ(?:τεμβριο[υσ])?|οκτ(?:ωβριο[υσ])?|νοε(?:μβριο[υσ])?|δεκ(?:εμβριο[υσ])?");

    const QRegularExpression &candidates()
    {
        // 4 a 8 dígitos ASCII, o dos grupos separados por un espacio o guion; no parte de una racha más larga, ni un teléfono, una fecha,
        // una hora, un importe, el final de una tarjeta, una referencia o un año.
        static const QRegularExpression regex(
            QStringLiteral("(?<![\\p{L}\\p{N}*#]|[€$£¥₹©]\\s{0,3}|[0-9][ \\-./,:]|\\b(?:(?:ending|ends)(?: in| with)?|ref|reference|order|invoice|id|no|tel|phone|call|τηλ)\\.?:? |\\b(?:eur|usd|gbp|chf|inr|rs|ευρω)\\.?\\s?|\\b(?:%1)\\.?,? |\\b(?:%1)\\.? [0-9]{1,2}(?:st|nd|rd|th)?, )"
                           "(?:[0-9]{4,8}|[0-9]{2,4}[ \\-][0-9]{2,4})"
                           "(?![\\p{L}\\p{N}…]|[ \\-./,:][0-9]|\\s?(?:eur|usd|gbp|chf|inr|euro|euros|ευρω|€|\\$|£))")
                .arg(Months),
            QRegularExpression::UseUnicodePropertiesOption);

        return regex;
    }

    const QRegularExpression &keywords()
    {
        // Un «código postal», «promo» o «de seguimiento» es de otra clase, no un código de acceso.
        static const QRegularExpression regex(
            QStringLiteral("(?<!\\p{L})(?<!(?:zip|postal|post|area|country|promo|coupon|voucher|discount|tracking|error|dial) )(?<!ταχυδρομικοσ )(?<!ταχυδρομικου )"
                           "(?:(?:code(?! postal)|otp|pin|verification|verify|password)s?(?!\\p{L})|κωδικ\\p{L}*|επαληθευσ\\p{L}*)"),
            QRegularExpression::UseUnicodePropertiesOption);

        return regex;
    }

    /// @brief true si entre @p a y @p b hay como mucho `MaxGap` caracteres y ningún salto de línea.
    bool near(const QString &text, int aStart, int aEnd, int bStart, int bEnd)
    {
        int from = 0;
        int to = 0;

        if (aEnd <= bStart)
        {
            from = aEnd;
            to = bStart;
        }
        else if (bEnd <= aStart)
        {
            from = bEnd;
            to = aStart;
        }

        if (to - from > MaxGap)
            return false;

        for (int i = from; i < to; ++i)
            if (text[i] == QLatin1Char('\n') || text[i] == QLatin1Char('\r'))
                return false;

        return true;
    }
} // namespace

QString OneTimeCode::find(const QString &text) { return search(text).code; }

QString OneTimeCode::fold(const QString &text)
{
    QString out;

    out.reserve(text.size());

    static const QHash<QChar, QChar> accents = {{u'ά', u'α'}, {u'έ', u'ε'}, {u'ή', u'η'}, {u'ί', u'ι'}, {u'ϊ', u'ι'}, {u'ΐ', u'ι'}, {u'ό', u'ο'}, {u'ύ', u'υ'}, {u'ϋ', u'υ'}, {u'ΰ', u'υ'}, {u'ώ', u'ω'}, {u'ς', u'σ'}};

    for (const QChar &ch : text)
    {
        // Un carácter por cada uno del original: las posiciones del resultado son las del texto.
        const QChar lower = ch.toLower();

        out.append(accents.value(lower, lower));
    }

    return out;
}

OneTimeCode::Search OneTimeCode::search(const QString &text)
{
    if (text.isEmpty())
        return {};

    const QString folded = fold(text);

    struct Span
    {
        int end = 0;
        int start = 0;
    };

    QList<Span> words;
    QRegularExpressionMatchIterator keywordMatches = keywords().globalMatch(folded);

    while (keywordMatches.hasNext())
    {
        const QRegularExpressionMatch match = keywordMatches.next();

        words.append({static_cast<int>(match.capturedEnd()), static_cast<int>(match.capturedStart())});
    }

    if (words.isEmpty())
        return {};

    QSet<QString> found;
    QRegularExpressionMatchIterator candidateMatches = candidates().globalMatch(folded);

    while (candidateMatches.hasNext())
    {
        const QRegularExpressionMatch match = candidateMatches.next();
        const int start = static_cast<int>(match.capturedStart());
        const int end = static_cast<int>(match.capturedEnd());
        bool close = false;

        // Solo la palabra clave más cercana por cada lado puede estar lo bastante cerca.
        for (const Span &word : words)
            close = close || near(folded, word.start, word.end, start, end);

        if (!close)
            continue;

        QString digits;

        for (const QChar &ch : match.captured())
            if (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))
                digits.append(ch);

        if (digits.size() >= 4)
            found.insert(digits);

        if (found.size() > 1)
            return {true, {}};
    }

    return found.size() == 1 ? Search{false, *found.begin()} : Search{};
}
