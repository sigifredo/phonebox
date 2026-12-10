

// own
#include <PairingCodes.hpp>

// qt
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutexLocker>
#include <QRandomGenerator>
#include <QUrl>

namespace
{
    /// @brief Compara sin cortar en el primer byte distinto.
    bool constantTimeEquals(const QByteArray &a, const QByteArray &b)
    {
        int diff = a.size() ^ b.size();

        for (qsizetype i = 0; i < a.size() && i < b.size(); ++i)
            diff |= static_cast<quint8>(a[i]) ^ static_cast<quint8>(b[i]);

        return diff == 0;
    }
} // namespace

void PairingCodes::cancel(qint64 attempt)
{
    QMutexLocker locker(&lock_);

    if (attempt == attempt_)
        code_.clear();
}

QString PairingCodes::check(const QString &fingerprint)
{
    if (fingerprint.size() < 8)
        return fingerprint.toUpper();

    return (fingerprint.left(4) + QLatin1Char(' ') + fingerprint.mid(4, 4)).toUpper();
}

bool PairingCodes::claim(const QString &code, qint64 nowMs)
{
    QMutexLocker locker(&lock_);

    if (code_.isEmpty() || code.isEmpty())
        return false;

    if (nowMs > expiresAt_)
    {
        code_.clear();

        return false;
    }

    if (!constantTimeEquals(code.toUtf8(), code_))
    {
        if (++failures_ >= MaxFailures)
            code_.clear();

        return false;
    }

    // Un teléfono por código.
    code_.clear();
    ++claims_;

    return true;
}

qint64 PairingCodes::claims() const
{
    QMutexLocker locker(&lock_);

    return claims_;
}

QString PairingCodes::link(const QString &pc, const QString &fingerprint, int port, const QStringList &hosts, const QString &code)
{
    QStringList escaped;

    for (const QString &host : hosts)
        escaped.append(QString::fromLatin1(QUrl::toPercentEncoding(host)));

    return QStringLiteral("https://ersinkoc.github.io/phonebox/pair/#v=1&pc=%1&fp=%2&port=%3&h=%4&c=%5").arg(QString::fromLatin1(QUrl::toPercentEncoding(pc)), fingerprint).arg(port).arg(escaped.join(QLatin1Char(',')), code);
}

QString PairingCodes::readClaimCode(const HttpRequest &request)
{
    // El límite de 1 KB lo pone la puerta para las peticiones sin clave; aquí también se corta.
    if (request.body.size() > 1024 || !request.header(QStringLiteral("content-type")).contains(QStringLiteral("json"), Qt::CaseInsensitive))
        return {};

    const QJsonValue code = QJsonDocument::fromJson(request.body).object().value(QStringLiteral("code"));

    if (!code.isString() || code.toString().isEmpty() || code.toString().size() > 64)
        return {};

    return code.toString();
}

PairingCodes::Started PairingCodes::start(qint64 nowMs)
{
    QByteArray random(16, '\0');

    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(random.data()), random.size() / 4);

    const QByteArray code = random.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    QMutexLocker locker(&lock_);

    code_ = code;
    expiresAt_ = nowMs + LifetimeMs;
    failures_ = 0;

    return {QString::fromLatin1(code), expiresAt_, ++attempt_};
}
