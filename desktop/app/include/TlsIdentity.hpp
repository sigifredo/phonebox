

#ifndef TLSIDENTITY_HPP
#define TLSIDENTITY_HPP

// qt
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QString>

/**
 * @brief El certificado TLS del agente: autofirmado, ECDSA P-256, válido por 20 años, guardado en `lan-cert.pfx` sin contraseña.
 *
 * El teléfono fija (pin) el SHA-256 del certificado, así que hay que reutilizar el archivo que ya existe: uno nuevo obliga a emparejar otra vez.
 */
class TlsIdentity
{
public:
    TlsIdentity() = default;

    /// @brief El certificado de @p configDir/lan-cert.pfx; si falta o está dañado, crea uno nuevo.
    static TlsIdentity loadOrCreate(const QString &configDir);

    /// @brief La configuración para un servidor TLS con esta identidad.
    QSslConfiguration configuration() const;

    /// @brief SHA-256 del certificado en DER, en hexadecimal y minúsculas.
    QString fingerprint() const;

    bool isValid() const;

private:
    QSslCertificate certificate_;
    QSslKey key_;
};

#endif
