

// own
#include <CameraFeeds.hpp>
#include <ConfigStore.hpp>
#include <PanelWidgets.hpp>

// qt
#include <QDateTime>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#define CLASS_NAME "CameraFeeds"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"

namespace
{
    qint64 now() { return QDateTime::currentMSecsSinceEpoch(); }

    QJsonObject sourceOf(const QJsonObject &cameras, const QString &id)
    {
        for (const QJsonValue &value : cameras.value(QStringLiteral("sources")).toArray())
            if (value.toObject().value(QStringLiteral("id")).toString() == id)
                return value.toObject();

        return {};
    }

    QString ffmpegPath(const QJsonObject &cameras)
    {
        const QString configured = cameras.value(QStringLiteral("ffmpeg")).toString().trimmed().remove(QLatin1Char('"'));

        if (!configured.isEmpty())
            return QFile::exists(configured) ? configured : QString();

        return QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    }

    bool sameCapture(const QJsonObject &a, const QJsonObject &b)
    {
        for (const char *key : {"kind", "url", "transport", "fps"})
            if (a.value(QLatin1String(key)) != b.value(QLatin1String(key)))
                return false;

        return true;
    }
} // namespace

CameraFeeds::CameraFeeds(const ConfigStore &config, QObject *parent)
    : QObject(parent)
    , config_(config)
{
    timer_.setInterval(1000);

    connect(&timer_, &QTimer::timeout, this, &CameraFeeds::tick);

    timer_.start();
}

CameraFeeds::~CameraFeeds()
{
    for (const QString &id : feeds_.keys())
        stop(id);
}

QStringList CameraFeeds::arguments(const QJsonObject &source)
{
    const int fps = qBound(1, source.value(QStringLiteral("fps")).toInt(DefaultFps), MaxFps);
    const QString url = source.value(QStringLiteral("url")).toString();
    // rtsps es TLS, que necesita TCP.
    const QString transport = source.value(QStringLiteral("transport")).toString() == QLatin1String("udp") && !url.startsWith(QStringLiteral("rtsps:"), Qt::CaseInsensitive) ? QStringLiteral("udp") : QStringLiteral("tcp");

    return {QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-rtsp_transport"), transport, QStringLiteral("-i"), url, QStringLiteral("-an"), QStringLiteral("-sn"), QStringLiteral("-dn"), QStringLiteral("-vf"), QStringLiteral("fps=%1,scale='min(1280,iw)':-2").arg(fps), QStringLiteral("-f"), QStringLiteral("image2pipe"), QStringLiteral("-c:v"), QStringLiteral("mjpeg"), QStringLiteral("-q:v"), QStringLiteral("6"), QStringLiteral("pipe:1")};
}

QString CameraFeeds::classify(const QString &error)
{
    const QString e = error.toLower();

    // No un «401» suelto: el texto de ffmpeg lleva punteros y la dirección ([rtsp @ 0x55d4401a2b0c], :5401, /stream401).
    if (e.contains(QStringLiteral("unauthorized")) || e.contains(QStringLiteral("authorization failed")) || e.contains(QStringLiteral("403 forbidden")))
        return QStringLiteral("login");

    for (const char *what : {"connection refused", "timed out", "no route to host", "unreachable", "could not resolve", "name or service not known", "no such host", "failed to resolve", "connection reset", "i/o error", "error number -138"})
        if (e.contains(QLatin1String(what)))
            return QStringLiteral("unreachable");

    return QStringLiteral("no-picture");
}

CameraFeeds::Answer CameraFeeds::frame(const QString &device, const QString &widgetKey, bool fresh, Route route, bool screenSign)
{
    const QJsonObject cfg = config_.get();
    const QJsonObject cameras = cfg.value(QStringLiteral("cameras")).toObject();
    bool found = false;
    const QJsonObject widget = PanelWidgets::find(config_, widgetKey, QStringLiteral("camera"), &found);

    Q_UNUSED(route)

    if (!found)
        return {{}, QStringLiteral("unknown"), 404};

    const QString id = widget.value(QStringLiteral("camera")).toString();
    const QJsonObject source = sourceOf(cameras, id);

    if (id.isEmpty() || source.isEmpty())
        return {{}, QStringLiteral("pick"), 404};

    // La pantalla del equipo como cámara es de Windows (gdigrab): aquí no existe.
    if (source.value(QStringLiteral("kind")).toString() == QLatin1String("desktop"))
        return {{}, QStringLiteral("screen-off"), 403};

    if (screenSign)
        return {{}, QStringLiteral("screen-changed"), 409};

    // Una cámara que arrancó con otros ajustes (el archivo se editó a mano) no se sirve con las reglas de estos: empieza de nuevo.
    if (feeds_.contains(id) && !sameCapture(feeds_[id].source, source))
        stop(id);

    if (!feeds_.contains(id))
    {
        if (feeds_.size() >= MaxRunning)
            return {{}, QStringLiteral("busy"), 503};

        feeds_[id].source = source;
    }

    Feed &feed = feeds_[id];
    const qint64 at = now();

    feed.wantedUntil = at + KeepMs;

    if (feed.process == nullptr && at >= feed.retryAt)
        start(id, feed);

    if (!feed.frame.isEmpty() && at - feed.frameAt <= FreshMs)
    {
        // El widget de este teléfono ya tiene esta imagen: 204, nada que bajar ni decodificar otra vez.
        const QString asker = device + QLatin1Char('\n') + widgetKey;

        if (!fresh && feed.served.value(asker, -1) == feed.frameSeq)
            return {{}, QStringLiteral("live"), 204};

        if (feed.served.size() > 64)
            feed.served.clear();

        feed.served[asker] = feed.frameSeq;

        return {feed.frame, QStringLiteral("live"), 200};
    }

    return {{}, feed.state, 503};
}

QString CameraFeeds::mask(const QString &text, const QString &url)
{
    if (text.isEmpty())
        return {};

    QString out = text;

    if (!url.isEmpty())
        out.replace(url, QStringLiteral("<camera>"), Qt::CaseInsensitive);

    // Primero los secretos: un servidor que se llame «token» no debe romper «token=» antes de taparlo.
    static const QRegularExpression userInfo(QStringLiteral("://[^/\\s@?#]*@"));
    static const QRegularExpression secret(QStringLiteral("((?:pass(?:word)?|pwd|token|key|auth|secret)=)[^&\\s]*"), QRegularExpression::CaseInsensitiveOption);

    out.replace(userInfo, QStringLiteral("://***@"));
    out.replace(secret, QStringLiteral("\\1***"));

    // ffmpeg también nombra el servidor por su cuenta; uno muy corto casaría dentro de otras palabras.
    const QString host = QUrl(url).host();

    if (host.size() >= 3)
        out.replace(host, QStringLiteral("<host>"), Qt::CaseInsensitive);

    return out.size() > 300 ? out.left(300) : out;
}

bool CameraFeeds::validUrl(const QString &url)
{
    const QUrl parsed(url);

    return parsed.isValid() && (parsed.scheme() == QLatin1String("rtsp") || parsed.scheme() == QLatin1String("rtsps")) && !parsed.host().isEmpty();
}

void CameraFeeds::start(const QString &id, Feed &feed)
{
    const QString ffmpeg = ffmpegPath(config_.get().value(QStringLiteral("cameras")).toObject());

    if (ffmpeg.isEmpty())
    {
        feed.state = QStringLiteral("no-ffmpeg");
        feed.retryAt = now() + 10000;

        return;
    }

    if (!validUrl(feed.source.value(QStringLiteral("url")).toString()))
    {
        feed.state = QStringLiteral("unreachable");
        feed.retryAt = now() + 10000;

        return;
    }

    auto *process = new QProcess(this);
    auto *splitter = new JpegSplitter();

    feed.process = process;
    feed.splitter = splitter;
    feed.startedAt = now();
    feed.gotFrame = false;
    feed.lastError.clear();

    if (feed.state != QLatin1String("no-picture") && feed.state != QLatin1String("unreachable") && feed.state != QLatin1String("login"))
        feed.state = QStringLiteral("starting");

    connect(process, &QProcess::readyReadStandardOutput, this, [this, id, process, splitter] {
        const QByteArray data = process->readAllStandardOutput();

        if (!feeds_.contains(id) || feeds_[id].process != process)
            return;

        for (const QByteArray &jpeg : splitter->push(data))
        {
            Feed &current = feeds_[id];

            current.frame = jpeg;
            current.frameAt = now();
            ++current.frameSeq;
            current.gotFrame = true;
            current.state = QStringLiteral("live");
            current.backoff = 0;
        }
    });
    // Se lee siempre: ffmpeg se queda parado si el tubo de errores se llena.
    connect(process, &QProcess::readyReadStandardError, this, [this, id, process] {
        const QString text = QString::fromUtf8(process->readAllStandardError()).trimmed();

        if (!text.isEmpty() && feeds_.contains(id) && feeds_[id].process == process)
            feeds_[id].lastError = text.right(2000);
    });
    process->start(ffmpeg, arguments(feed.source));

    PHONEBOX_INFO() << QStringLiteral("cámara %1: arrancada").arg(feed.source.value(QStringLiteral("name")).toString());
}

void CameraFeeds::stop(const QString &id)
{
    if (!feeds_.contains(id))
        return;

    Feed feed = feeds_.take(id);

    if (feed.process != nullptr)
    {
        feed.process->disconnect(this);
        feed.process->kill();
        feed.process->waitForFinished(500);
        feed.process->deleteLater();
    }

    delete feed.splitter;
}

void CameraFeeds::tick()
{
    const qint64 at = now();

    for (const QString &id : feeds_.keys())
    {
        Feed &feed = feeds_[id];

        if (at >= feed.wantedUntil)
        {
            PHONEBOX_INFO() << QStringLiteral("cámara %1: parada (no se ve)").arg(feed.source.value(QStringLiteral("name")).toString());
            stop(id);

            continue;
        }

        if (feed.process == nullptr)
        {
            if (at >= feed.retryAt)
                start(id, feed);

            continue;
        }

        const bool ended = feed.process->state() == QProcess::NotRunning;
        const bool stalled = at - (feed.gotFrame ? feed.frameAt : feed.startedAt) > StallMs;

        if (!ended && !stalled)
            continue;

        // ffmpeg puede esperar mucho a una cámara inalcanzable sin decir nada: el silencio antes de la primera imagen cuenta como inalcanzable.
        feed.state = !feed.lastError.isEmpty() ? classify(feed.lastError) : (feed.gotFrame ? QStringLiteral("no-picture") : QStringLiteral("unreachable"));
        PHONEBOX_INFO() << QStringLiteral("cámara %1: %2 (%3)").arg(feed.source.value(QStringLiteral("name")).toString(), ended ? QStringLiteral("ffmpeg terminó") : QStringLiteral("sin imagen"), mask(feed.lastError, feed.source.value(QStringLiteral("url")).toString()));

        feed.process->disconnect(this);
        feed.process->kill();
        feed.process->waitForFinished(500);
        feed.process->deleteLater();
        feed.process = nullptr;
        delete feed.splitter;
        feed.splitter = nullptr;
        feed.frame.clear();
        feed.backoff = qMin(MaxBackoffMs, feed.backoff == 0 ? 2000 : feed.backoff * 2);
        feed.retryAt = at + feed.backoff;
    }
}
