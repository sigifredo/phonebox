

// own
#include <WebhookBody.hpp>

// qt
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QtMath>

QJsonValue WebhookBody::parseValue(const QString &text)
{
    bool ok = false;
    const double number = text.toDouble(&ok);

    if (ok && qIsFinite(number))
        return number;

    if (text == QLatin1String("true") || text == QLatin1String("false"))
        return text == QLatin1String("true");

    return text;
}

QJsonValue WebhookBody::read(const HttpRequest &request, QString &error)
{
    if (request.query.hasQueryItem(QStringLiteral("value")))
        return parseValue(request.queryValue(QStringLiteral("value")));

    if (request.body.size() > MaxBytes)
    {
        error = QStringLiteral("body too large (max %1 KB)").arg(MaxBytes / 1024);

        return {};
    }

    const QByteArray text = request.body.trimmed();

    if (request.header(QStringLiteral("content-type")).contains(QStringLiteral("json"), Qt::CaseInsensitive))
    {
        // QJsonDocument no lee un valor suelto: se envuelve en un arreglo.
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson("[" + (text.isEmpty() ? QByteArray("null") : text) + "]", &parseError);

        if (parseError.error != QJsonParseError::NoError || document.array().size() != 1)
        {
            error = QStringLiteral("invalid JSON: ") + parseError.errorString();

            return {};
        }

        return document.array().first();
    }

    return parseValue(QString::fromUtf8(text));
}
