

// own
#include <PairRequests.hpp>

// qt
#include <QCryptographicHash>
#include <QMutexLocker>
#include <QRandomGenerator>
#include <QRegularExpression>

namespace
{
    bool isNonce(const QString &text)
    {
        static const QRegularExpression pattern(QStringLiteral("^[0-9a-f]{32}$"));

        return pattern.match(text).hasMatch();
    }

    bool isFingerprint(const QString &text)
    {
        static const QRegularExpression pattern(QStringLiteral("^[0-9a-f]{64}$"));

        return pattern.match(text).hasMatch();
    }

    QString randomHex(int bytes)
    {
        QByteArray data(bytes, 0);

        for (int i = 0; i < bytes; ++i)
            data[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));

        return QString::fromLatin1(data.toHex());
    }

    bool constantTimeEquals(const QByteArray &a, const QByteArray &b)
    {
        int diff = a.size() ^ b.size();

        for (qsizetype i = 0; i < a.size() && i < b.size(); ++i)
            diff |= static_cast<quint8>(a[i]) ^ static_cast<quint8>(b[i]);

        return diff == 0;
    }
} // namespace

PairRequests::PairRequests(QObject *parent)
    : QObject(parent)
{
}

bool PairRequests::accept(const QString &id, qint64 nowMs)
{
    {
        QMutexLocker locker(&lock_);

        if (!has_ || entry_.id != id || !alive(nowMs) || entry_.state != State::Pending)
            return false;

        entry_.state = State::Accepted;
    }

    emit finished(id);

    return true;
}

bool PairRequests::begin(const QString &name, const QString &phoneNonce, const QString &fingerprint, qint64 nowMs, Pending &out, int &status)
{
    QString id;

    {
        QMutexLocker locker(&lock_);

        if (!isNonce(phoneNonce) || !isFingerprint(fingerprint) || sanitizeName(name).isEmpty())
        {
            status = 400;

            return false;
        }

        while (!recent_.isEmpty() && nowMs - recent_.first() >= 60000)
            recent_.removeFirst();

        if (recent_.size() >= MaxPerMinute)
        {
            status = 429;

            return false;
        }

        // Una solicitud viva y sin resolver bloquea a las demás: nadie en la red puede tapar la que el usuario está mirando con otras.
        if (alive(nowMs) && entry_.state == State::Pending)
        {
            status = 409;

            return false;
        }

        recent_.append(nowMs);

        entry_ = Entry();
        entry_.id = randomHex(8);
        entry_.name = sanitizeName(name);
        entry_.phoneNonce = phoneNonce;
        entry_.agentNonce = randomHex(16);
        entry_.code = code(fingerprint, phoneNonce, entry_.agentNonce);
        entry_.expiresAt = nowMs + LifetimeMs;
        has_ = true;
        id = entry_.id;
        out = Pending{entry_.agentNonce, entry_.code, entry_.expiresAt, entry_.id, entry_.name};
    }

    emit requested(id);

    return true;
}

QString PairRequests::code(const QString &fingerprint, const QString &phoneNonce, const QString &agentNonce)
{
    QByteArray data = QByteArrayLiteral("phonebox-pair-v1");

    data += QByteArray::fromHex(fingerprint.toLatin1());
    data += QByteArray::fromHex(phoneNonce.toLatin1());
    data += QByteArray::fromHex(agentNonce.toLatin1());

    const QByteArray hash = QCryptographicHash::hash(data, QCryptographicHash::Sha256);
    const quint32 value = (static_cast<quint32>(static_cast<quint8>(hash[0])) << 24) | (static_cast<quint32>(static_cast<quint8>(hash[1])) << 16) | (static_cast<quint32>(static_cast<quint8>(hash[2])) << 8) | static_cast<quint8>(hash[3]);

    return QStringLiteral("%1").arg(value % 1000000, 6, 10, QLatin1Char('0'));
}

bool PairRequests::current(qint64 nowMs, Pending &out) const
{
    QMutexLocker locker(&lock_);

    if (!alive(nowMs) || entry_.state != State::Pending)
        return false;

    out = Pending{entry_.agentNonce, entry_.code, entry_.expiresAt, entry_.id, entry_.name};

    return true;
}

PairRequests::State PairRequests::poll(const QString &id, const QString &phoneNonce, qint64 nowMs)
{
    QString expired;
    State result = State::Unknown;

    {
        QMutexLocker locker(&lock_);

        // Quien no conoce el valor al azar del teléfono no puede ni saber si la solicitud existe.
        if (!has_ || entry_.id != id || !constantTimeEquals(entry_.phoneNonce.toLatin1(), phoneNonce.toLatin1()))
            return State::Unknown;

        if (entry_.state == State::Accepted)
        {
            // Se entrega una sola vez.
            if (entry_.delivered)
                return State::Unknown;

            entry_.delivered = true;
            has_ = false;

            return State::Accepted;
        }

        if (!alive(nowMs))
        {
            if (entry_.state == State::Pending)
                expired = entry_.id;

            result = State::Expired;
            has_ = false;
        }
        else
        {
            result = entry_.state;

            if (result == State::Rejected)
                has_ = false;
        }
    }

    if (!expired.isEmpty())
        emit finished(expired);

    return result;
}

bool PairRequests::reject(const QString &id)
{
    {
        QMutexLocker locker(&lock_);

        if (!has_ || entry_.id != id || entry_.state != State::Pending)
            return false;

        entry_.state = State::Rejected;
    }

    emit finished(id);

    return true;
}

QString PairRequests::sanitizeName(const QString &name)
{
    QString out;

    for (const QChar c : name)
    {
        // Sin control, sin marcas de dirección del texto (que pueden invertir lo que sigue) y sin saltos.
        if (c.category() == QChar::Other_Control || c.category() == QChar::Other_Format || c == QChar::LineSeparator || c == QChar::ParagraphSeparator)
            continue;

        out.append(c);
    }

    return out.simplified().left(MaxName);
}

bool PairRequests::alive(qint64 nowMs) const { return has_ && nowMs < entry_.expiresAt; }
