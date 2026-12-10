

#ifndef PAIRINGCODES_HPP
#define PAIRINGCODES_HPP

// own
#include <HttpRequest.hpp>

// qt
#include <QByteArray>
#include <QMutex>
#include <QString>
#include <QStringList>

/**
 * @brief Emparejar un teléfono por Wi-Fi sin USB con un código de un solo uso.
 *
 * Los ajustes piden un código y muestran un QR con un enlace: nombre de la PC, direcciones, puerto Wi-Fi, huella del certificado y el código. El
 * teléfono abre el enlace, fija el certificado con la huella y cambia el código por la clave Wi-Fi sobre TLS (`POST /api/pair/claim`). La clave
 * nunca va en el QR; un código sirve una vez y unos minutos.
 */
class PairingCodes
{
public:
    /// @brief Un emparejamiento iniciado: el código, cuándo vence y su número de intento.
    struct Started
    {
        QString code;
        qint64 expiresAt = 0;
        qint64 attempt = 0;
    };

    /// @brief Vida de un código, en milisegundos.
    static constexpr qint64 LifetimeMs = 5 * 60000;

    /// @brief Códigos equivocados antes de descartar el actual (tiene 128 bits al azar: esto solo frena el ruido).
    static constexpr int MaxFailures = 10;

    /// @brief Termina un emparejamiento cuando se cierra su diálogo; uno más nuevo (otro intento) no se toca.
    void cancel(qint64 attempt);

    /// @brief El inicio de la parte de la huella ("AB12 CD34"): los ajustes lo muestran junto al QR y el teléfono en su confirmación.
    static QString check(const QString &fingerprint);

    /// @brief true una sola vez para el código vigente y sin vencer; uno usado, vencido o equivocado da false.
    bool claim(const QString &code, qint64 nowMs);

    /// @brief Cuántos teléfonos se han emparejado con un código desde que arrancó el agente.
    qint64 claims() const;

    /// @brief El enlace del QR. Todo va tras `#`, que los navegadores no envían, así que abrirlo en un navegador no filtra el código al servidor web.
    static QString link(const QString &pc, const QString &fingerprint, int port, const QStringList &hosts, const QString &code);

    /// @brief El código de un `POST /api/pair/claim`, o vacío. Cualquiera en la red puede mandarlo sin clave: todo cuerpo malo es un rechazo simple.
    static QString readClaimCode(const HttpRequest &request);

    /// @brief Inicia un emparejamiento; el código anterior deja de valer.
    Started start(qint64 nowMs);

private:
    qint64 attempt_ = 0;
    qint64 claims_ = 0;
    QByteArray code_;
    qint64 expiresAt_ = 0;
    int failures_ = 0;
    mutable QMutex lock_;
};

#endif
