

#ifndef HTTPRESPONSE_HPP
#define HTTPRESPONSE_HPP

// qt
#include <QByteArray>
#include <QJsonValue>
#include <QList>
#include <QPair>
#include <QString>

/**
 * @brief La respuesta a una petición: estado, tipo, cuerpo y encabezados extra.
 */
class HttpResponse
{
public:
    QByteArray body;
    QString contentType;
    QList<QPair<QString, QString>> headers;
    int status = 200;

    /// @brief Un cuerpo de bytes con su tipo.
    static HttpResponse bytes(const QByteArray &body, const QString &contentType, int status = 200);

    /// @brief Sin cuerpo.
    static HttpResponse empty(int status = 204);

    /// @brief `{"error": "<mensaje>"}` con el estado dado.
    static HttpResponse error(int status, const QString &message);

    /// @brief Un valor JSON en camelCase tal como llega.
    static HttpResponse json(const QJsonValue &value, int status = 200);

    /// @brief Texto UTF-8.
    static HttpResponse text(const QString &text, int status = 200);

    /// @brief El texto estándar del estado (`OK`, `Not Found`...).
    static QString reason(int status);
};

#endif
