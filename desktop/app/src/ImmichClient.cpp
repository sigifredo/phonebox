

// own
#include <ImmichClient.hpp>

// qt
#include <algorithm>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>

namespace
{
    const QString BadKey = QStringLiteral("The Immich API key has characters that are not allowed");
    const QString NotImmich = QStringLiteral("That doesn't look like an Immich server");
    const QString TimedOut = QStringLiteral("The Immich server didn't answer in time");
    const QString Unreachable = QStringLiteral("The Immich server can't be reached");
} // namespace

ImmichClient::ImmichClient(QNetworkAccessManager &network, const QUrl &server, const QString &key)
    : key_(key)
    , network_(network)
    , server_(server)
{
}

void ImmichClient::albumAssets(const QString &album, int limit, std::function<void(QList<Asset>, QString)> done)
{
    if (!isGuid(album))
    {
        done({}, QStringLiteral("Choose an album in Settings › Display"));

        return;
    }

    // Las páginas se piden una tras otra; el estado vive en el cierre.
    struct State
    {
        QList<Asset> assets;
        QSet<QString> seen;
    };
    auto state = QSharedPointer<State>::create();
    auto next = QSharedPointer<std::function<void(int)>>::create();
    std::function<void(QList<Asset>, QString)> finish = std::move(done);

    *next = [this, album, limit, state, next, finish](int page) {
        const QByteArray request = QJsonDocument(QJsonObject{{"albumIds", QJsonArray{album}}, {"type", "IMAGE"}, {"size", PageSize}, {"page", page}}).toJson(QJsonDocument::Compact);

        send(QStringLiteral("api/search/metadata"), request, MaxJsonBytes, [state, next, finish, page, limit](QByteArray body, QString error) {
            if (body.isEmpty())
            {
                // Un 400 o un 404 puede ser un álbum borrado o un servidor que no entiende el filtro: no se dice cuál.
                finish({}, error == QLatin1String("Immich couldn't find that") ? QStringLiteral("Immich couldn't read that album") : error);

                return;
            }

            const QJsonObject assets = QJsonDocument::fromJson(body).object().value(QStringLiteral("assets")).toObject();

            if (!assets.value(QStringLiteral("items")).isArray())
            {
                finish({}, NotImmich);

                return;
            }

            for (const QJsonValue &value : assets.value(QStringLiteral("items")).toArray())
            {
                const QJsonObject item = value.toObject();
                const QString id = item.value(QStringLiteral("id")).toString();

                if (item.value(QStringLiteral("type")).toString() != QLatin1String("IMAGE") || !isGuid(id) || state->seen.contains(id) || item.value(QStringLiteral("isTrashed")).toBool())
                    continue;

                state->seen.insert(id);
                state->assets.append(Asset{id, item.value(QStringLiteral("originalFileName")).toString()});

                if (state->assets.size() >= limit)
                    break;
            }

            const bool more = !assets.value(QStringLiteral("nextPage")).toString().isEmpty() && page < MaxPages && state->assets.size() < limit;

            if (more)
                (*next)(page + 1);
            else
                finish(state->assets, {});
        });
    };

    (*next)(1);
}

void ImmichClient::albums(std::function<void(QList<Album>, QString)> done)
{
    send(QStringLiteral("api/albums"), {}, MaxJsonBytes, [done = std::move(done)](QByteArray body, QString error) {
        if (body.isEmpty())
        {
            done({}, error);

            return;
        }

        const QJsonDocument document = QJsonDocument::fromJson(body);

        if (!document.isArray())
        {
            done({}, NotImmich);

            return;
        }

        QList<Album> out;

        for (const QJsonValue &value : document.array())
        {
            const QJsonObject item = value.toObject();

            if (!isGuid(item.value(QStringLiteral("id")).toString()))
                continue;

            out.append(Album{item.value(QStringLiteral("assetCount")).toInt(), item.value(QStringLiteral("id")).toString(), item.value(QStringLiteral("albumName")).toString()});

            if (out.size() >= MaxAlbums)
                break;
        }

        std::sort(out.begin(), out.end(), [](const Album &a, const Album &b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
        done(out, {});
    });
}

bool ImmichClient::isTransient(const QString &error) { return error == Unreachable || error == TimedOut || error.startsWith(QStringLiteral("The Immich server answered 5")); }

QUrl ImmichClient::parseServer(const QString &url)
{
    QString text = url.trimmed();

    while (text.endsWith(QLatin1Char('/')))
        text.chop(1);

    const QUrl parsed(text + QLatin1Char('/'));

    if (text.isEmpty() || !parsed.isValid() || (parsed.scheme() != QLatin1String("http") && parsed.scheme() != QLatin1String("https")) || parsed.host().isEmpty() || !parsed.userInfo().isEmpty() || parsed.hasQuery() || parsed.hasFragment())
        return {};

    return parsed;
}

void ImmichClient::preview(const QString &asset, std::function<void(QByteArray, QString)> done)
{
    if (!isGuid(asset))
    {
        done({}, QStringLiteral("Unknown photo"));

        return;
    }

    send(QStringLiteral("api/assets/%1/thumbnail?size=preview").arg(asset), {}, MaxImageBytes, std::move(done));
}

bool ImmichClient::isGuid(const QString &text)
{
    static const QRegularExpression guid(QStringLiteral("^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$"));

    return guid.match(text).hasMatch();
}

void ImmichClient::send(const QString &path, const QByteArray &json, qint64 max, std::function<void(QByteArray, QString)> done)
{
    // Una cabecera no admite caracteres de control ni nada fuera de ASCII: se rechaza aquí.
    for (const QChar ch : key_)
        if (ch.unicode() < 32 || ch.unicode() > '~')
        {
            done({}, BadKey);

            return;
        }

    QNetworkRequest request(server_.resolved(QUrl(path)));

    request.setRawHeader("x-api-key", key_.toLatin1());
    // Una redirección nunca se sigue: podría llevar la clave a otra dirección.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(TimeoutMs);

    QNetworkReply *reply = json.isEmpty() ? network_.get(request) : (request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json")), network_.post(request, json));

    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, max, done = std::move(done)] {
        reply->deleteLater();

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        if (status == 401)
        {
            done({}, QStringLiteral("The Immich server rejected the API key"));

            return;
        }

        if (status == 403)
        {
            done({}, QStringLiteral("The Immich server rejected the API key"));

            return;
        }

        if (status == 404 || status == 400)
        {
            done({}, QStringLiteral("Immich couldn't find that"));

            return;
        }

        if (status == 0)
        {
            done({}, reply->error() == QNetworkReply::TimeoutError || reply->error() == QNetworkReply::OperationCanceledError ? TimedOut : Unreachable);

            return;
        }

        if (status < 200 || status >= 300)
        {
            done({}, QStringLiteral("The Immich server answered %1").arg(status));

            return;
        }

        const QByteArray body = reply->readAll();

        if (body.size() > max)
        {
            done({}, QStringLiteral("The Immich answer is too large"));

            return;
        }

        done(body, {});
    });
}
