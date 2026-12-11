

// own
#include <Mouse.hpp>

// std
#include <cstdlib>

namespace
{
    Mouse::Sink &sink()
    {
        static Mouse::Sink value;

        return value;
    }

    int &verticalRest()
    {
        static int value = 0;

        return value;
    }

    int &horizontalRest()
    {
        static int value = 0;

        return value;
    }

    bool notches(int &rest, int delta, int up, int down, const char *name)
    {
        if (delta == 0)
            return true;

        if (sink())
        {
            sink()(QString::fromLatin1(name), 0, delta);

            return true;
        }

        rest += delta;

        const int steps = std::abs(rest) / Mouse::Notch;

        if (steps == 0)
            return true;

        const int button = rest > 0 ? up : down;
        bool ok = true;

        rest -= (rest > 0 ? 1 : -1) * steps * Mouse::Notch;

        for (int i = 0; i < steps; ++i)
            ok = Mouse::platformButton(button, true) && Mouse::platformButton(button, false) && ok;

        return ok;
    }
} // namespace

bool Mouse::click()
{
    if (sink())
    {
        sink()(QStringLiteral("click"), 0, 0);

        return true;
    }

    return platformButton(Left, true) && platformButton(Left, false);
}

bool Mouse::down()
{
    if (sink())
    {
        sink()(QStringLiteral("down"), 0, 0);

        return true;
    }

    return platformButton(Left, true);
}

bool Mouse::hscroll(int delta) { return notches(horizontalRest(), delta, 7, 6, "hscroll"); }

bool Mouse::move(int dx, int dy)
{
    if (sink())
    {
        sink()(QStringLiteral("move"), dx, dy);

        return true;
    }

    return platformMove(dx, dy);
}

bool Mouse::rightClick()
{
    if (sink())
    {
        sink()(QStringLiteral("rightclick"), 0, 0);

        return true;
    }

    return platformButton(Right, true) && platformButton(Right, false);
}

bool Mouse::scroll(int delta) { return notches(verticalRest(), delta, 4, 5, "scroll"); }

void Mouse::setSink(const Sink &value) { sink() = value; }

bool Mouse::up()
{
    if (sink())
    {
        sink()(QStringLiteral("up"), 0, 0);

        return true;
    }

    return platformButton(Left, false);
}
