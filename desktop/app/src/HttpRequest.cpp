

// own
#include <HttpRequest.hpp>

QString HttpRequest::header(const QString &name) const { return headers.value(name.toLower()); }

QString HttpRequest::queryValue(const QString &name, const QString &fallback) const
{
    if (!query.hasQueryItem(name))
        return fallback;

    QString value = query.queryItemValue(name, QUrl::FullyDecoded);

    value.replace(QLatin1Char('+'), QLatin1Char(' '));

    return value;
}

QString HttpRequest::rawQuery() const { return query.toString(QUrl::FullyEncoded); }
