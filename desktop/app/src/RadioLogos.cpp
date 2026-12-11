

// own
#include <FeedProxy.hpp>
#include <RadioLogos.hpp>

// qt
#include <QCryptographicHash>
#include <QHostInfo>
#include <QJsonArray>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>

namespace
{
    constexpr int MaxMemoryEntries = 128;

    QString clean(const QString &label)
    {
        QString text = label;

        // «Radio X (en vivo) - HD»: lo que va entre paréntesis o corchetes no ayuda a las iniciales.
        text.remove(QRegularExpression(QStringLiteral("[\\(\\[][^\\)\\]]*[\\)\\]]")));

        return text.simplified();
    }
} // namespace

RadioLogos::RadioLogos(QObject *parent)
    : QObject(parent)
{
}

void RadioLogos::get(const QJsonObject &config, const QString &id, std::function<void(Logo, bool)> done)
{
    QJsonObject action;

    if (!id.isEmpty() && id.size() <= 128)
        for (const QJsonValue &value : config.value(QStringLiteral("controls")).toObject().value(QStringLiteral("actions")).toArray())
            if (value.toObject().value(QStringLiteral("id")).toString() == id && value.toObject().value(QStringLiteral("kind")).toString() == QLatin1String("radio"))
                action = value.toObject();

    if (action.isEmpty())
    {
        done({}, false);

        return;
    }

    const QString icon = action.value(QStringLiteral("icon")).toString().trimmed();
    const QString label = action.value(QStringLiteral("label")).toString();
    const QString key = id + QLatin1Char('\n') + icon + QLatin1Char('\n') + label;

    if (cache_.contains(key))
    {
        done(cache_[key], true);

        return;
    }

    const auto fallback = [this, key, label, done] {
        const Logo logo{monogram(label), true, QStringLiteral("image/svg+xml")};

        done(logo, true);
    };

    const QUrl url(icon);

    if (icon.isEmpty() || !url.isValid())
    {
        fallback();

        return;
    }

    download(url, 0, [this, key, fallback, done](QByteArray bytes) {
        const QString type = imageType(bytes);

        if (type.isEmpty())
        {
            fallback();

            return;
        }

        if (cache_.size() >= MaxMemoryEntries)
            cache_.clear();

        const Logo logo{bytes, false, type};

        cache_.insert(key, logo);
        done(logo, true);
    });
}

QString RadioLogos::imageType(const QByteArray &bytes)
{
    if (bytes.startsWith("\x89PNG\r\n\x1a\n"))
        return QStringLiteral("image/png");

    if (bytes.startsWith("\xff\xd8\xff"))
        return QStringLiteral("image/jpeg");

    if (bytes.startsWith("GIF87a") || bytes.startsWith("GIF89a"))
        return QStringLiteral("image/gif");

    if (bytes.size() > 12 && bytes.startsWith("RIFF") && bytes.mid(8, 4) == "WEBP")
        return QStringLiteral("image/webp");

    // Un SVG de un tercero puede llevar scripts: solo se aceptan imágenes raster.
    return {};
}

QByteArray RadioLogos::monogram(const QString &label)
{
    const QString text = clean(label.isEmpty() ? QStringLiteral("FM") : label);
    const QStringList words = text.split(QRegularExpression(QStringLiteral("[ \\-_.]+")), Qt::SkipEmptyParts);
    QString initials;

    if (words.isEmpty())
        initials = QStringLiteral("FM");
    else if (words.size() == 1)
        initials = words[0].left(2).toUpper();
    else
        initials = (words[0].left(1) + words[1].left(1)).toUpper();

    const int hue = QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).at(0) & 0xff;
    const int h1 = hue * 360 / 256;
    const int h2 = (h1 + 38) % 360;

    return QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 160 160\"><defs><linearGradient id=\"g\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\"><stop offset=\"0%\" stop-color=\"hsl(%1,72%,36%)\"/><stop offset=\"100%\" stop-color=\"hsl(%2,78%,18%)\"/></linearGradient></defs><rect width=\"160\" height=\"160\" rx=\"28\" fill=\"url(#g)\"/><circle cx=\"80\" cy=\"80\" r=\"60\" fill=\"none\" stroke=\"rgba(255,255,255,0.14)\" stroke-width=\"2\"/><text x=\"80\" y=\"96\" text-anchor=\"middle\" font-family=\"system-ui,sans-serif\" font-size=\"52\" font-weight=\"800\" letter-spacing=\"1\" fill=\"#ffffff\">%3</text></svg>")
        .arg(h1)
        .arg(h2)
        .arg(initials.toHtmlEscaped())
        .toUtf8();
}

void RadioLogos::download(const QUrl &url, int hops, std::function<void(QByteArray)> done)
{
    if (hops > MaxRedirects || (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https")) || url.host().isEmpty())
    {
        done({});

        return;
    }

    // Primero se mira a dónde apunta el nombre: una dirección privada o local nunca se visita.
    QHostInfo::lookupHost(url.host(), this, [this, url, hops, done = std::move(done)](const QHostInfo &info) {
        bool allPublic = !info.addresses().isEmpty();

        for (const QHostAddress &address : info.addresses())
            allPublic = allPublic && FeedProxy::isPublicAddress(address);

        if (!allPublic)
        {
            done({});

            return;
        }

        QNetworkRequest request(url);

        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setTransferTimeout(6000);

        QNetworkReply *reply = network_.get(request);

        connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
            if (received > MaxImageBytes)
                reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, url, hops, done] {
            reply->deleteLater();

            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

            if (status >= 300 && status < 400)
            {
                const QUrl next = url.resolved(reply->header(QNetworkRequest::LocationHeader).toUrl());

                // De https no se baja a http.
                if (url.scheme() == QLatin1String("https") && next.scheme() != QLatin1String("https"))
                {
                    done({});

                    return;
                }

                download(next, hops + 1, done);

                return;
            }

            const QByteArray body = status == 200 ? reply->readAll() : QByteArray();

            done(body.size() <= MaxImageBytes ? body : QByteArray());
        });
    });
}
