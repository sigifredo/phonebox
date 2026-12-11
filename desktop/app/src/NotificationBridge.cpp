

// own
#include <NotificationBridge.hpp>
#include <OneTimeCode.hpp>

// qt
#include <QCryptographicHash>
#include <QDateTime>
#include <QProcess>
#include <QStandardPaths>

namespace
{
    constexpr int MaxRemembered = 500;
} // namespace

NotificationBridge::NotificationBridge(ClipboardBridge *clipboard, std::function<QPair<bool, bool>()> settings, std::function<void(const Post &)> show, std::function<qint64()> clock, QObject *parent)
    : QObject(parent)
    , clipboard_(clipboard)
    , clock_(clock ? std::move(clock) : [] { return QDateTime::currentMSecsSinceEpoch(); })
    , settings_(std::move(settings))
    , show_(std::move(show))
{
    drainTimer_.setInterval(1000);
    connect(&drainTimer_, &QTimer::timeout, this, &NotificationBridge::drain);
    drainTimer_.start();
}

void NotificationBridge::drain()
{
    // Lo que estaba en la cola cuando el usuario apagó el puente se descarta, nunca se muestra.
    if (!enabled())
    {
        queue_.clear();
        windows_.clear();

        return;
    }

    while (!queue_.isEmpty())
        show_(queue_.takeFirst());

    const qint64 now = clock_();

    for (auto it = windows_.begin(); it != windows_.end();)
    {
        if (it->held > 0 && now - it->heldSince >= BurstWindowMs)
        {
            show_(Post{QString(), QString(), QStringLiteral("%1 more from %2").arg(it->held).arg(it.key())});
            it->held = 0;
        }

        bool quiet = it->held == 0;

        for (qint64 time : it->times)
            quiet = quiet && now - time >= BurstWindowMs;

        // Una app callada durante una ventana entera no necesita entrada.
        it = quiet ? windows_.erase(it) : std::next(it);
    }
}

bool NotificationBridge::enabled() const { return settings_().first; }

NotificationBridge::Result NotificationBridge::receive(const Phone &phone, const QString &device)
{
    const QPair<bool, bool> settings = settings_();

    if (!settings.first)
        return Result::Off;

    const bool isCall = phone.category == QLatin1String("call") || phone.category == QLatin1String("missed_call");
    const QString app = cut(phone.app.trimmed().isEmpty() ? phone.package : phone.app, MaxApp);
    const QString title = cut(phone.title, MaxTitle);
    const QString text = cut(phone.text, MaxText);
    const qint64 now = clock_();
    const QString seenKey = device + QLatin1Char('|') + phone.key;
    const QString digest = QString::fromLatin1(QCryptographicHash::hash((title + QLatin1Char('\n') + text + QLatin1Char('\n') + phone.category).toUtf8(), QCryptographicHash::Sha256).toHex());

    if (seen_.value(seenKey) == digest)
        return Result::Duplicate;

    if (!seen_.contains(seenKey))
    {
        seenOrder_.append(seenKey);

        while (seenOrder_.size() > MaxRemembered)
            seen_.remove(seenOrder_.takeFirst());
    }

    seen_[seenKey] = digest;

    // Un código de acceso se copia al momento, no tras la cola: es lo que el usuario está esperando.
    bool copied = false;

    if (!isCall && settings.second && clipboard_)
    {
        // El título solo se mira si el texto no tenía ni un candidato: dos códigos en el texto son una duda, no un motivo para probar el título.
        const OneTimeCode::Search fromText = OneTimeCode::search(phone.text);
        const QString code = !fromText.code.isEmpty() ? fromText.code : (fromText.ambiguous ? QString() : OneTimeCode::find(phone.title));

        copied = !code.isEmpty() && clipboard_->writeLocalOnly(code);
    }

    Window &window = windows_[app];

    window.times.erase(std::remove_if(window.times.begin(), window.times.end(), [now](qint64 time) { return now - time >= BurstWindowMs; }), window.times.end());

    if (window.times.size() >= BurstLimit)
    {
        // Un «N más de App» sale al acabar esta ventana.
        if (window.held++ == 0)
            window.heldSince = now;

        return Result::Queued;
    }

    window.times.append(now);

    QStringList parts;

    if (phone.category == QLatin1String("call"))
        parts.append(QStringLiteral("Incoming call"));
    else if (phone.category == QLatin1String("missed_call") || !title.isEmpty())
        parts.append(app);

    if (copied)
        parts.append(QStringLiteral("Code copied"));

    queue_.append(Post{text, parts.join(QStringLiteral(" · ")), title.isEmpty() ? app : title});

    while (queue_.size() > MaxQueued)
        queue_.removeFirst();

    return Result::Queued;
}

void NotificationBridge::showWithNotifySend(const Post &post)
{
    const QString program = QStandardPaths::findExecutable(QStringLiteral("notify-send"));

    if (program.isEmpty())
        return;

    // Los textos van como argumentos sueltos, sin shell. `--` evita que un título que empiece por `-` sea una opción.
    QStringList args{QStringLiteral("--app-name=PhoneBox"), QStringLiteral("--"), post.title, post.subtitle.isEmpty() ? post.body : (post.body.isEmpty() ? post.subtitle : post.subtitle + QLatin1Char('\n') + post.body)};

    QProcess::startDetached(program, args);
}

bool NotificationBridge::supported() { return !QStandardPaths::findExecutable(QStringLiteral("notify-send")).isEmpty(); }

QString NotificationBridge::cut(const QString &text, int max) { return text.size() > max ? text.left(max - 1) + QStringLiteral("…") : text; }
