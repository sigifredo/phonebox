

#ifndef PHONEREGISTRY_HPP
#define PHONEREGISTRY_HPP

// qt
#include <QHash>
#include <QList>
#include <QMutex>
#include <QString>

/**
 * @brief Los teléfonos que hablan con este agente (mandan `X-PhoneBox-Device` y `X-PhoneBox-Model`), para que los ajustes den páginas propias a cada uno.
 *
 * Se recuerdan mientras el agente corre.
 */
class PhoneRegistry
{
public:
    /// @brief Un teléfono visto: su id, modelo, cuándo habló por última vez y por dónde (`USB` o `Wi-Fi`).
    struct Seen
    {
        QString id;
        QString model;
        qint64 lastSeen = 0;
        QString via;
    };

    /// @brief Todos los vistos.
    QList<Seen> all() const;

    /// @brief Anota que @p id habló ahora. Un id que no parece de un teléfono (letras y dígitos, hasta 32) se ignora. Un modelo vacío es "Android phone".
    void touch(const QString &id, const QString &model, const QString &via);

private:
    mutable QMutex lock_;
    QHash<QString, Seen> seen_;
};

#endif
