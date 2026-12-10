

#ifndef LOOSEJSON_HPP
#define LOOSEJSON_HPP

// qt
#include <QByteArray>
#include <QJsonDocument>
#include <QJsonParseError>

/**
 * @brief JSON tolerante: `config.json` admite comentarios y comas finales, que `QJsonDocument` rechaza.
 */
class LooseJson
{
public:
    LooseJson() = delete;

    /// @brief Quita los comentarios `//` y de bloque y las comas antes de un cierre, sin tocar el interior de los textos.
    static QByteArray clean(const QByteArray &text);

    /// @brief Limpia @p text (y su marca de orden de bytes) y lo lee.
    static QJsonDocument parse(const QByteArray &text, QJsonParseError *error = nullptr);
};

#endif
