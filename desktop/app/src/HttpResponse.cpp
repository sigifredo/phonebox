

// own
#include <HttpResponse.hpp>

// qt
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

HttpResponse HttpResponse::bytes(const QByteArray &body, const QString &contentType, int status)
{
    HttpResponse response;

    response.body = body;
    response.contentType = contentType;
    response.status = status;

    return response;
}

HttpResponse HttpResponse::empty(int status)
{
    HttpResponse response;

    response.status = status;

    return response;
}

HttpResponse HttpResponse::error(int status, const QString &message) { return json(QJsonObject{{"error", message}}, status); }

HttpResponse HttpResponse::json(const QJsonValue &value, int status)
{
    QJsonDocument document;

    if (value.isArray())
        document = QJsonDocument(value.toArray());
    else if (value.isObject())
        document = QJsonDocument(value.toObject());
    else
        document = QJsonDocument(QJsonArray{value});

    QByteArray body = document.toJson(QJsonDocument::Compact);

    // Un valor suelto (null, número, texto) se manda sin el arreglo que Qt necesita para escribirlo.
    if (!value.isArray() && !value.isObject())
        body = body.mid(1, body.size() - 2);

    return bytes(body, QStringLiteral("application/json; charset=utf-8"), status);
}

QString HttpResponse::reason(int status)
{
    switch (status)
    {
    case 100:
        return QStringLiteral("Continue");
    case 200:
        return QStringLiteral("OK");
    case 204:
        return QStringLiteral("No Content");
    case 400:
        return QStringLiteral("Bad Request");
    case 401:
        return QStringLiteral("Unauthorized");
    case 403:
        return QStringLiteral("Forbidden");
    case 404:
        return QStringLiteral("Not Found");
    case 405:
        return QStringLiteral("Method Not Allowed");
    case 408:
        return QStringLiteral("Request Timeout");
    case 409:
        return QStringLiteral("Conflict");
    case 413:
        return QStringLiteral("Payload Too Large");
    case 431:
        return QStringLiteral("Request Header Fields Too Large");
    case 500:
        return QStringLiteral("Internal Server Error");
    case 501:
        return QStringLiteral("Not Implemented");
    default:
        return QStringLiteral("Status");
    }
}

HttpResponse HttpResponse::text(const QString &text, int status) { return bytes(text.toUtf8(), QStringLiteral("text/plain; charset=utf-8"), status); }
