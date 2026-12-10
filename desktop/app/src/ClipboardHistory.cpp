

// own
#include <ClipboardHistory.hpp>

// qt
#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QJsonObject>
#include <QMimeData>
#include <QMutexLocker>

ClipboardHistory::ClipboardHistory(std::function<bool()> recording, QObject *parent)
    : QObject(parent)
    , recording_(std::move(recording))
{
    if (QGuiApplication::clipboard())
        connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &ClipboardHistory::changed);
}

QList<ClipboardHistory::Item> ClipboardHistory::add(const QList<Item> &items, const QString &text, int id, qint64 at)
{
    if (text.trimmed().isEmpty() || text.size() > MaxChars)
        return items;

    QList<Item> next;

    for (const Item &item : items)
        if (item.text != text)
            next.append(item);

    next.prepend(Item{at, static_cast<int>(text.size()), id, text});

    while (next.size() > MaxItems)
        next.removeLast();

    return next;
}

void ClipboardHistory::clear()
{
    QMutexLocker locker(&lock_);

    items_.clear();
}

QJsonArray ClipboardHistory::snapshot()
{
    QMutexLocker locker(&lock_);
    QJsonArray array;

    for (const Item &item : items_)
        array.append(QJsonObject{{"id", item.id}, {"text", item.text.size() > ShownChars ? item.text.left(ShownChars) + QStringLiteral("…") : item.text}, {"chars", item.chars}, {"at", static_cast<double>(item.at)}});

    return array;
}

ClipboardHistory::Use ClipboardHistory::use(int id)
{
    QString text;
    bool found = false;

    {
        QMutexLocker locker(&lock_);

        for (const Item &item : items_)
            if (item.id == id)
            {
                text = item.text;
                found = true;
            }
    }

    if (!found)
        return Use::Gone;

    if (!QGuiApplication::clipboard())
        return Use::Busy;

    QGuiApplication::clipboard()->setText(text);

    return Use::Done;
}

void ClipboardHistory::changed()
{
    if (!recording_())
    {
        clear();

        return;
    }

    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();

    // Una copia que el programa marca como privada (gestores de contraseñas) no se toma.
    if (!mime || !mime->hasText() || mime->hasFormat(QStringLiteral("x-kde-passwordManagerHint")))
        return;

    QMutexLocker locker(&lock_);
    const QList<Item> next = add(items_, mime->text(), nextId_, QDateTime::currentMSecsSinceEpoch());

    if (next.size() != items_.size() || (!next.isEmpty() && (items_.isEmpty() || next.first().id == nextId_)))
        if (!next.isEmpty() && next.first().id == nextId_)
            ++nextId_;

    items_ = next;
}
