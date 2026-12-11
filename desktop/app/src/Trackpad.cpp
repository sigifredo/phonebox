

// own
#include <ConfigStore.hpp>
#include <Mouse.hpp>
#include <Trackpad.hpp>

// qt
#include <QJsonDocument>
#include <QtGlobal>

// std
#include <cmath>

namespace
{
    bool &leftDown()
    {
        static bool value = false;

        return value;
    }

    /// @brief El número del campo @p key acotado a ±@p limit, o 0 si falta o no es finito.
    int clamped(const QJsonObject &message, const char *key, int limit)
    {
        const QJsonValue value = message.value(QLatin1String(key));

        if (!value.isDouble() || !std::isfinite(value.toDouble()))
            return 0;

        return qBound(-limit, static_cast<int>(std::lround(value.toDouble())), limit);
    }
} // namespace

bool Trackpad::allowed(const ConfigStore &config)
{
    for (const QJsonObject &widget : config.widgets(QStringLiteral("trackpad")))
        if (widget.value(QStringLiteral("options")).toObject().value(QStringLiteral("control")).toBool())
            return true;

    return false;
}

void Trackpad::execute(const QJsonObject &message)
{
    const QString action = (message.contains(QStringLiteral("type")) ? message.value(QStringLiteral("type")) : message.value(QStringLiteral("action"))).toString().toLower();

    if (action == QLatin1String("move"))
    {
        const int dx = clamped(message, "dx", MaxMovement);
        const int dy = clamped(message, "dy", MaxMovement);

        if (dx != 0 || dy != 0)
            Mouse::move(dx, dy);
    }
    else if (action == QLatin1String("click"))
    {
        leftDown() = false;
        Mouse::click();
    }
    else if (action == QLatin1String("mousedown") || action == QLatin1String("down"))
    {
        leftDown() = true;
        Mouse::down();
    }
    else if (action == QLatin1String("mouseup") || action == QLatin1String("up"))
    {
        leftDown() = false;
        Mouse::up();
    }
    else if (action == QLatin1String("rightclick"))
    {
        Mouse::rightClick();
    }
    else if (action == QLatin1String("scroll"))
    {
        const int horizontal = clamped(message, "dx", MaxScroll);
        const int vertical = message.contains(QStringLiteral("delta")) ? clamped(message, "delta", MaxScroll) : clamped(message, "dy", MaxScroll);

        if (horizontal != 0)
            Mouse::hscroll(horizontal);

        if (vertical != 0)
            Mouse::scroll(vertical);
    }
    else if (action == QLatin1String("hscroll"))
    {
        const int delta = message.contains(QStringLiteral("delta")) ? clamped(message, "delta", MaxScroll) : clamped(message, "dx", MaxScroll);

        if (delta != 0)
            Mouse::hscroll(delta);
    }
    // swipe3up, pinch...: gestos de macOS; en este sistema se ignoran.
}

void Trackpad::process(const QByteArray &payload, const ConfigStore &config)
{
    if (!allowed(config))
        return;

    const QJsonDocument document = QJsonDocument::fromJson(payload);

    if (document.isObject())
        execute(document.object());
}

void Trackpad::release()
{
    if (leftDown())
    {
        leftDown() = false;
        Mouse::up();
    }
}
