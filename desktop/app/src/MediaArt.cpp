

// own
#include <FeedProxy.hpp>
#include <MediaArt.hpp>

// qt
#include <QFile>
#include <QHostAddress>
#include <QHostInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QTimer>
#include <QUrl>

MediaArt::MediaArt(QObject *parent)
    : QObject(parent)
{
}

QByteArray MediaArt::bytes() const { return bytes_; }

int MediaArt::id() const { return id_; }

QString MediaArt::mime() const { return mime_; }

QString MediaArt::mimeOf(const QByteArray &data)
{
    if (data.startsWith("\x89PNG\r\n\x1a\n"))
        return QStringLiteral("image/png");

    if (data.startsWith("\xff\xd8\xff"))
        return QStringLiteral("image/jpeg");

    if (data.size() > 12 && data.startsWith("RIFF") && data.mid(8, 4) == "WEBP")
        return QStringLiteral("image/webp");

    if (data.startsWith("GIF87a") || data.startsWith("GIF89a"))
        return QStringLiteral("image/gif");

    return {};
}

void MediaArt::request(const QString &url)
{
    if (url == url_)
        return;

    url_ = url;
    bytes_.clear();
    mime_.clear();
    id_ = 0;

    if (url.isEmpty())
        return;

    const QUrl target(url);

    if (target.isLocalFile())
    {
        QFile file(target.toLocalFile());

        if (file.open(QIODevice::ReadOnly) && file.size() <= MaxBytes)
            finish(url, file.read(MaxBytes + 1));

        return;
    }

    if (target.scheme() != QLatin1String("https") || target.host().isEmpty() || !QHostAddress(target.host()).isNull())
        return;

    // El nombre debe resolverse solo a direcciones públicas antes de pedir nada.
    QPointer<MediaArt> self(this);

    QHostInfo::lookupHost(target.host(), this, [self, url, target](const QHostInfo &info) {
        if (!self || url != self->url_ || info.error() != QHostInfo::NoError || info.addresses().isEmpty())
            return;

        for (const QHostAddress &address : info.addresses())
            if (!FeedProxy::isPublicAddress(address))
                return;

        QNetworkRequest request(target);

        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setTransferTimeout(5000);

        QNetworkReply *reply = self->network_.get(request);

        QObject::connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
            if (received > MaxBytes)
                reply->abort();
        });
        QObject::connect(reply, &QNetworkReply::finished, self, [self, reply, url] {
            reply->deleteLater();

            if (self && reply->error() == QNetworkReply::NoError)
                self->finish(url, reply->readAll());
        });
    });
}

void MediaArt::finish(const QString &url, const QByteArray &data)
{
    // Ya cambió la carátula mientras esta cargaba: se descarta.
    if (url != url_)
        return;

    const QString type = mimeOf(data);

    if (type.isEmpty() || data.size() > MaxBytes)
    {
        bytes_.clear();
        mime_.clear();
        id_ = 0;

        return;
    }

    if (data != bytes_)
        ++generation_;

    bytes_ = data;
    mime_ = type;
    id_ = generation_;
}
