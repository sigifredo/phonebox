

#ifndef WEBHOOKBODY_HPP
#define WEBHOOKBODY_HPP

// own
#include <HttpRequest.hpp>

// qt
#include <QJsonValue>
#include <QString>

/**
 * @brief El cuerpo de un webhook: JSON tal cual, o cualquier otra cosa como texto recortado; `?value=` gana si viene.
 */
class WebhookBody
{
public:
    WebhookBody() = delete;

    /// @brief Máximo del cuerpo en bytes.
    static constexpr int MaxBytes = 64 * 1024;

    /// @brief "21.5" es un número, "true" un booleano y todo lo demás un texto.
    static QJsonValue parseValue(const QString &text);

    /// @brief Lee @p request. Si no vale, @p error dice por qué.
    static QJsonValue read(const HttpRequest &request, QString &error);
};

#endif
