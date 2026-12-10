

#ifndef HTTPREQUEST_HPP
#define HTTPREQUEST_HPP

// qt
#include <QByteArray>
#include <QHash>
#include <QString>
#include <QUrlQuery>

/**
 * @brief Una petición HTTP/1.1 ya leída: método, ruta, parámetros, encabezados (con la clave en minúsculas) y cuerpo.
 */
class HttpRequest
{
public:
    QByteArray body;
    QHash<QString, QString> headers;
    bool isTls = false;
    quint16 localPort = 0;
    QString method;
    QString path;
    QUrlQuery query;

    /// @brief El encabezado @p name (no distingue mayúsculas), o vacío.
    QString header(const QString &name) const;

    /// @brief El parámetro @p name de la consulta (con `+` como espacio), o @p fallback.
    QString queryValue(const QString &name, const QString &fallback = {}) const;

    /// @brief Lo que sigue a `?` en el destino original, sin decodificar.
    QString rawQuery() const;
};

#endif
