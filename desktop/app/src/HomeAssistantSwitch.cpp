

// own
#include <HomeAssistantSwitch.hpp>

// qt
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

QString HomeAssistantSwitch::serviceUrl(const QString &url, bool on)
{
    const QUrl address(url.trimmed());

    if (!address.isValid() || address.isRelative() || (address.scheme() != QLatin1String("http") && address.scheme() != QLatin1String("https")) || address.host().isEmpty())
        return {};

    QString base = address.toString(QUrl::RemoveQuery | QUrl::RemoveFragment);

    while (base.endsWith(QLatin1Char('/')))
        base.chop(1);

    return base + QStringLiteral("/api/services/homeassistant/") + (on ? QStringLiteral("turn_on") : QStringLiteral("turn_off"));
}

QString HomeAssistantSwitch::turn(const QString &url, const QString &token, const QString &entity, bool on)
{
    if (!entity.contains(QLatin1Char('.')))
        return QStringLiteral("not an entity id");

    const QString service = serviceUrl(url, on);

    if (service.isEmpty())
        return QStringLiteral("Home Assistant address must be an absolute HTTP or HTTPS URL");

    QNetworkAccessManager network;
    QNetworkRequest request{QUrl(service)};

    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    request.setTransferTimeout(8000);

    QNetworkReply *reply = network.post(request, QJsonDocument(QJsonObject{{"entity_id", entity}}).toJson(QJsonDocument::Compact));
    QEventLoop loop;

    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    QString error;

    if (reply->error() == QNetworkReply::OperationCanceledError || reply->error() == QNetworkReply::TimeoutError)
        error = QStringLiteral("Home Assistant did not answer");
    else if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).isValid() && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() >= 400)
        error = QStringLiteral("Home Assistant answered %1").arg(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
    else if (reply->error() != QNetworkReply::NoError)
        error = reply->errorString();

    reply->deleteLater();

    return error;
}
