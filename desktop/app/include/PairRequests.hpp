

#ifndef PAIRREQUESTS_HPP
#define PAIRREQUESTS_HPP

// qt
#include <QByteArray>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QString>

/**
 * @brief Emparejar un teléfono que encontró este PC en la red, sin QR ni cable: el teléfono pide emparejarse, los dos muestran el mismo número de seis
 * dígitos y quien está frente al PC lo acepta.
 *
 * El número sale de la huella del certificado que el teléfono vio al conectar y de dos valores al azar, uno de cada lado. Si alguien se interpone con
 * otro certificado, el teléfono calcula un número distinto del que muestra el PC y el usuario no acepta. Hasta que se acepta, el teléfono no recibe nada.
 * Cualquiera en la red puede pedir sin clave, así que hay una sola solicitud viva a la vez y un límite de solicitudes por minuto.
 */
class PairRequests : public QObject
{
    Q_OBJECT

public:
    /// @brief En qué va una solicitud.
    enum class State
    {
        Accepted,
        Expired,
        Pending,
        Rejected,
        Unknown
    };

    /// @brief Lo que el PC muestra de una solicitud viva.
    struct Pending
    {
        QString agentNonce;
        QString code;
        qint64 expiresAt = 0;
        QString id;
        QString name;
    };

    explicit PairRequests(QObject *parent = nullptr);

    /// @brief Vida de una solicitud, en milisegundos.
    static constexpr qint64 LifetimeMs = 2 * 60000;

    /// @brief Largo del nombre del teléfono que se muestra.
    static constexpr int MaxName = 60;

    /// @brief Solicitudes aceptadas a crear por minuto como mucho (quien no puede pedir más, recibe 429).
    static constexpr int MaxPerMinute = 6;

    /// @brief Acepta la solicitud @p id (la entrega al teléfono en su siguiente consulta). false si ya no está viva.
    bool accept(const QString &id, qint64 nowMs);

    /// @brief Una solicitud nueva. Devuelve false (y @p status 400, 409 o 429) si los datos no sirven, ya hay otra viva o se pide demasiado.
    bool begin(const QString &name, const QString &phoneNonce, const QString &fingerprint, qint64 nowMs, Pending &out, int &status);

    /// @brief El número de seis dígitos de una solicitud: SHA-256 de la huella (32 bytes en hexadecimal) y los dos valores al azar.
    static QString code(const QString &fingerprint, const QString &phoneNonce, const QString &agentNonce);

    /// @brief La solicitud viva, si hay.
    bool current(qint64 nowMs, Pending &out) const;

    /// @brief El estado de @p id para el teléfono que tiene @p phoneNonce. Una solicitud aceptada se entrega una sola vez.
    State poll(const QString &id, const QString &phoneNonce, qint64 nowMs);

    /// @brief Rechaza la solicitud @p id.
    bool reject(const QString &id);

    /// @brief Un nombre de teléfono apto para mostrar: sin caracteres de control ni de dirección del texto, y recortado.
    static QString sanitizeName(const QString &name);

signals:
    /// @brief La solicitud terminó (aceptada, rechazada o vencida): hay que cerrar su diálogo.
    void finished(const QString &id);

    /// @brief Llegó una solicitud: hay que mostrarla en el PC.
    void requested(const QString &id);

private:
    struct Entry
    {
        qint64 expiresAt = 0;
        QString id;
        QString name;
        QString phoneNonce;
        QString agentNonce;
        QString code;
        State state = State::Pending;
        bool delivered = false;
    };

    Entry entry_;
    bool has_ = false;
    mutable QMutex lock_;
    QList<qint64> recent_;

    bool alive(qint64 nowMs) const;
};

#endif
