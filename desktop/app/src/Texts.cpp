

// own
#include <Texts.hpp>

// qt
#include <QLocale>

QString Texts::txt(const char *es, const char *en, const char *fr)
{
    switch (QLocale().language())
    {
    case QLocale::Spanish:
        return QString::fromUtf8(es);
    case QLocale::French:
        return QString::fromUtf8(fr);
    default:
        return QString::fromUtf8(en);
    }
}
