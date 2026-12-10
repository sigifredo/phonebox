

// own
#include <PhoneRegistry.hpp>

// qt
#include <QDateTime>
#include <QMutexLocker>

QList<PhoneRegistry::Seen> PhoneRegistry::all() const
{
    QMutexLocker locker(&lock_);

    return seen_.values();
}

void PhoneRegistry::touch(const QString &id, const QString &model, const QString &via)
{
    if (id.isEmpty() || id.size() > 32)
        return;

    for (const QChar c : id)
        if (c.unicode() >= 128 || !c.isLetterOrNumber())
            return;

    // El modelo es texto imprimible, hasta 40 caracteres.
    QString clean;

    for (const QChar c : model)
        if (c.unicode() >= ' ' && c.unicode() <= '~' && clean.size() < 40)
            clean.append(c);

    QMutexLocker locker(&lock_);

    seen_.insert(id, {id, clean.trimmed().isEmpty() ? QStringLiteral("Android phone") : clean, QDateTime::currentMSecsSinceEpoch(), via});
}
