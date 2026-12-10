

// own
#include <TlsIdentity.hpp>
#include <AppPaths.hpp>

// openssl
#include <openssl/bio.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/pkcs12.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

// qt
#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHostInfo>
#include <QSslSocket>

#define CLASS_NAME "TlsIdentity"
#define PHONEBOX_INFO() qInfo().noquote() << "[" CLASS_NAME "]"
#define PHONEBOX_WARNING() qWarning().noquote() << "[" CLASS_NAME "]"

namespace
{
    constexpr long TwentyYears = 20L * 365 * 24 * 3600;

    bool addExtension(X509 *cert, int nid, const char *value)
    {
        X509V3_CTX context;

        X509V3_set_ctx_nodb(&context);
        X509V3_set_ctx(&context, cert, cert, nullptr, nullptr, 0);

        X509_EXTENSION *extension = X509V3_EXT_conf_nid(nullptr, &context, nid, const_cast<char *>(value));

        if (extension == nullptr)
            return false;

        const bool added = X509_add_ext(cert, extension, -1) == 1;

        X509_EXTENSION_free(extension);

        return added;
    }

    /// @brief Crea el par de claves y el certificado autofirmado, y devuelve el archivo PKCS#12 (sin contraseña).
    QByteArray createPkcs12()
    {
        EVP_PKEY *key = EVP_EC_gen("P-256");
        X509 *cert = X509_new();
        QByteArray out;

        if (key != nullptr && cert != nullptr)
        {
            const QByteArray subject = QByteArrayLiteral("PhoneBox agent (") + QHostInfo::localHostName().toUtf8() + ')';
            ASN1_INTEGER_set(X509_get_serialNumber(cert), static_cast<long>(QDateTime::currentSecsSinceEpoch()));
            X509_gmtime_adj(X509_getm_notBefore(cert), -24 * 3600);
            X509_gmtime_adj(X509_getm_notAfter(cert), TwentyYears);
            X509_set_version(cert, 2);
            X509_set_pubkey(cert, key);

            X509_NAME *name = X509_get_subject_name(cert);

            X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_UTF8, reinterpret_cast<const unsigned char *>(subject.constData()), static_cast<int>(subject.size()), -1, 0);
            X509_set_issuer_name(cert, name);

            addExtension(cert, NID_basic_constraints, "critical,CA:FALSE");
            addExtension(cert, NID_key_usage, "critical,digitalSignature");
            addExtension(cert, NID_ext_key_usage, "serverAuth");

            if (X509_sign(cert, key, EVP_sha256()) > 0)
            {
                PKCS12 *pkcs12 = PKCS12_create(nullptr, nullptr, key, cert, nullptr, 0, 0, 0, 0, 0);

                if (pkcs12 != nullptr)
                {
                    BIO *bio = BIO_new(BIO_s_mem());

                    if (bio != nullptr && i2d_PKCS12_bio(bio, pkcs12) == 1)
                    {
                        char *data = nullptr;
                        const long size = BIO_get_mem_data(bio, &data);

                        out = QByteArray(data, static_cast<qsizetype>(size));
                    }

                    BIO_free(bio);
                    PKCS12_free(pkcs12);
                }
            }
        }

        X509_free(cert);
        EVP_PKEY_free(key);

        return out;
    }

    bool load(const QByteArray &pkcs12, QSslKey &key, QSslCertificate &certificate)
    {
        QSslCertificate leaf;
        QList<QSslCertificate> chain;
        QByteArray data = pkcs12;

        QBuffer buffer(&data);

        buffer.open(QIODevice::ReadOnly);

        return QSslCertificate::importPkcs12(&buffer, &key, &leaf, &chain, QByteArray()) && !leaf.isNull() && !key.isNull() && ((certificate = leaf), true);
    }
} // namespace

QSslConfiguration TlsIdentity::configuration() const
{
    QSslConfiguration configuration = QSslConfiguration::defaultConfiguration();

    configuration.setLocalCertificate(certificate_);
    configuration.setPrivateKey(key_);
    configuration.setPeerVerifyMode(QSslSocket::VerifyNone);
    configuration.setProtocol(QSsl::TlsV1_2OrLater);

    return configuration;
}

QString TlsIdentity::fingerprint() const { return QString::fromLatin1(certificate_.digest(QCryptographicHash::Sha256).toHex().toLower()); }

bool TlsIdentity::isValid() const { return !certificate_.isNull() && !key_.isNull(); }

TlsIdentity TlsIdentity::loadOrCreate(const QString &configDir)
{
    TlsIdentity identity;
    const QString path = QDir(configDir).filePath(QStringLiteral("lan-cert.pfx"));

    if (QFile::exists(path))
    {
        AppPaths::restrictToOwner(path);

        QFile file(path);

        if (file.open(QIODevice::ReadOnly) && load(file.readAll(), identity.key_, identity.certificate_))
            return identity;

        PHONEBOX_WARNING() << "lan-cert.pfx está dañado: se crea uno nuevo (el teléfono tendrá que emparejarse otra vez)";
    }

    const QByteArray pkcs12 = createPkcs12();

    if (pkcs12.isEmpty() || !AppPaths::writePrivate(path, pkcs12) || !load(pkcs12, identity.key_, identity.certificate_))
    {
        PHONEBOX_WARNING() << "no se pudo crear el certificado TLS";

        return {};
    }

    PHONEBOX_INFO() << "certificado TLS nuevo en" << path;

    return identity;
}
