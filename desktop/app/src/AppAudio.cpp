

// own
#include <AppAudio.hpp>
#include <ToolRunner.hpp>

// qt
#include <QRegularExpression>
#include <QtGlobal>

namespace
{
    QList<AppAudio::Stream> list()
    {
#if defined(Q_OS_LINUX)
        QByteArray out;

        if (ToolRunner::run(QStringLiteral("pactl"), {QStringLiteral("list"), QStringLiteral("sink-inputs")}, &out))
            return AppAudio::parse(QString::fromUtf8(out));
#endif

        return {};
    }

    std::optional<AppAudio::Level> summarize(const QList<AppAudio::Stream> &streams)
    {
        if (streams.isEmpty())
            return std::nullopt;

        int volume = 0;
        bool muted = true;

        for (const AppAudio::Stream &stream : streams)
        {
            volume = qMax(volume, stream.volume);
            muted = muted && stream.muted;
        }

        return AppAudio::Level{muted, volume};
    }
} // namespace

bool AppAudio::apply(const QList<Stream> &streams, int volume, int mute)
{
#if defined(Q_OS_LINUX)
    bool ok = false;

    for (const Stream &stream : streams)
    {
        if (volume >= 0)
            ok = ToolRunner::run(QStringLiteral("pactl"), {QStringLiteral("set-sink-input-volume"), QString::number(stream.index), QStringLiteral("%1%").arg(qBound(0, volume, 100))}) || ok;

        if (mute >= 0)
            ok = ToolRunner::run(QStringLiteral("pactl"), {QStringLiteral("set-sink-input-mute"), QString::number(stream.index), QString::number(mute)}) || ok;
    }

    return ok;
#else
    Q_UNUSED(streams)
    Q_UNUSED(volume)
    Q_UNUSED(mute)

    return false;
#endif
}

QList<AppAudio::Stream> AppAudio::matching(const QList<Stream> &streams, const QString &app)
{
    QList<Stream> out;
    const QString wanted = app.trimmed().toLower();

    if (wanted.isEmpty())
        return out;

    for (const Stream &stream : streams)
    {
        const QString name = stream.name.toLower();
        const QString binary = stream.binary.toLower();

        // Un nombre de MPRIS puede llevar el proceso detrás (`firefox.instance123`): se compara la primera parte.
        const QString head = wanted.section(QLatin1Char('.'), 0, 0);

        if (name == wanted || binary == wanted || name == head || binary == head || (head.size() >= 3 && (binary.contains(head) || name.contains(head))))
            out.append(stream);
    }

    return out;
}

QList<AppAudio::Stream> AppAudio::parse(const QString &text)
{
    QList<Stream> out;
    static const QRegularExpression header(QStringLiteral("^Sink Input #(\\d+)"));
    static const QRegularExpression percent(QStringLiteral("(\\d+)%"));
    static const QRegularExpression property(QStringLiteral("^\\s*([\\w.\\-]+)\\s*=\\s*\"(.*)\"\\s*$"));
    Stream current;
    bool open = false;

    for (const QString &line : text.split(QLatin1Char('\n')))
    {
        const QRegularExpressionMatch start = header.match(line);

        if (start.hasMatch())
        {
            if (open)
                out.append(current);

            current = Stream();
            current.index = start.captured(1).toInt();
            open = true;

            continue;
        }

        if (!open)
            continue;

        const QString trimmed = line.trimmed();

        if (trimmed.startsWith(QLatin1String("Mute:")))
            current.muted = trimmed.contains(QLatin1String("yes"));
        else if (trimmed.startsWith(QLatin1String("Volume:")))
            current.volume = percent.match(trimmed).hasMatch() ? percent.match(trimmed).captured(1).toInt() : 0;
        else if (const QRegularExpressionMatch prop = property.match(line); prop.hasMatch())
        {
            if (prop.captured(1) == QLatin1String("application.name"))
                current.name = prop.captured(2);
            else if (prop.captured(1) == QLatin1String("application.process.binary"))
                current.binary = prop.captured(2);
        }
    }

    if (open)
        out.append(current);

    return out;
}

std::optional<AppAudio::Level> AppAudio::read(const QString &app) { return summarize(matching(list(), app)); }

std::optional<AppAudio::Level> AppAudio::set(const QString &app, int level, const QString &op)
{
#if defined(Q_OS_LINUX)
    const QList<Stream> streams = matching(list(), app);
    const std::optional<Level> now = summarize(streams);

    if (!now)
        return std::nullopt;

    int volume = -1;
    int mute = -1;

    if (op == QLatin1String("up"))
        volume = qMin(100, now->volume + 5);
    else if (op == QLatin1String("down"))
        volume = qMax(0, now->volume - 5);
    else if (op == QLatin1String("mute"))
        mute = now->muted ? 0 : 1;
    else if (level >= 0)
        volume = qBound(0, level, 100);

    if (volume < 0 && mute < 0)
        return std::nullopt;

    bool ok = false;

    for (const Stream &stream : streams)
    {
        if (volume >= 0)
            ok = ToolRunner::run(QStringLiteral("pactl"), {QStringLiteral("set-sink-input-volume"), QString::number(stream.index), QStringLiteral("%1%").arg(volume)}) || ok;

        // Subir el volumen quita el silencio.
        if (mute >= 0 || volume > 0)
            ok = ToolRunner::run(QStringLiteral("pactl"), {QStringLiteral("set-sink-input-mute"), QString::number(stream.index), QString::number(mute >= 0 ? mute : 0)}) || ok;
    }

    if (!ok)
        return std::nullopt;

    return Level{mute >= 0 ? mute == 1 : false, volume >= 0 ? volume : now->volume};
#else
    Q_UNUSED(app)
    Q_UNUSED(level)
    Q_UNUSED(op)

    return std::nullopt;
#endif
}

QList<AppAudio::Stream> AppAudio::streams() { return list(); }
