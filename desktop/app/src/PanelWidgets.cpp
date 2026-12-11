

// own
#include <ConfigStore.hpp>
#include <PanelWidgets.hpp>

// qt
#include <QJsonArray>
#include <QJsonDocument>

namespace
{
    constexpr int MaxChildren = 12;

    /// @brief Los hijos de una pila: sus `options.widgets`, que puede ser una lista o un texto con una lista.
    QJsonArray children(const QJsonObject &stack)
    {
        QJsonValue raw = stack.value(QStringLiteral("options")).toObject().value(QStringLiteral("widgets"));

        if (raw.isString())
            raw = QJsonDocument::fromJson(raw.toString().toUtf8()).array();

        return raw.toArray();
    }
} // namespace

QJsonObject PanelWidgets::find(const ConfigStore &config, const QString &key, const QString &type, bool *found)
{
    if (found != nullptr)
        *found = false;

    if (key.isEmpty())
        return {};

    for (const QJsonValue &pageValue : config.get().value(QStringLiteral("pages")).toArray())
    {
        const QJsonObject page = pageValue.toObject();

        if (!page.value(QStringLiteral("enabled")).toBool(true))
            continue;

        const QString prefix = page.value(QStringLiteral("id")).toString() + QLatin1Char('/');

        for (const QJsonValue &widgetValue : page.value(QStringLiteral("widgets")).toArray())
        {
            const QJsonObject widget = widgetValue.toObject();
            const QString id = prefix + widget.value(QStringLiteral("id")).toString();

            if (widget.value(QStringLiteral("type")).toString() == type && id == key)
            {
                if (found != nullptr)
                    *found = true;

                return widget.value(QStringLiteral("options")).toObject();
            }

            if (widget.value(QStringLiteral("type")).toString() != QLatin1String("stack"))
                continue;

            const QJsonArray cards = children(widget);

            for (int i = 0; i < cards.size() && i < MaxChildren; ++i)
            {
                const QJsonObject child = cards[i].toObject();
                const QString childId = child.contains(QStringLiteral("id")) ? child.value(QStringLiteral("id")).toString() : QStringLiteral("card-%1").arg(i);

                if (child.value(QStringLiteral("type")).toString() == type && id + QLatin1Char(':') + childId == key && child.value(QStringLiteral("enabled")).toBool(true) && child.value(QStringLiteral("active")).toBool(true))
                {
                    if (found != nullptr)
                        *found = true;

                    return child.value(QStringLiteral("options")).toObject();
                }
            }
        }
    }

    return {};
}
