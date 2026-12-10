

#ifndef FEEDPROXY_HPP
#define FEEDPROXY_HPP

// own
#include <HttpResponse.hpp>

// qt
#include <QHostAddress>
#include <QObject>
#include <QSslSocket>
#include <QTimer>
#include <QUrl>

// std
#include <functional>

/**
 * @brief Proxy HTTPS estricto para los feeds públicos de los widgets, cuando el teléfono acoplado no tiene internet propio. Solo por USB y local.
 *
 * Solo atiende un puñado de hosts conocidos, en HTTPS y su puerto estándar. Resuelve el nombre, rechaza cualquier dirección que no sea pública
 * (SSRF y rebinding de DNS) y se conecta a la dirección ya validada, no al nombre. No sigue redirecciones y limita el tamaño y el tiempo.
 */
class FeedProxy : public QObject
{
    Q_OBJECT

public:
    using Done = std::function<void(HttpResponse)>;

    /// @brief Máximo de bytes de la respuesta de un feed.
    static constexpr int MaxResponseBytes = 1024 * 1024;

    /// @brief Atiende @p rawUrl y llama a @p done una sola vez; el objeto se destruye solo después.
    static void fetch(const QString &rawUrl, Done done, QObject *parent);

    /// @brief true si @p address es una dirección pública que se puede visitar (no loopback, privada, local, de documentación ni reservada).
    static bool isPublicAddress(const QHostAddress &address);

    /// @brief true si @p rawUrl es una URL HTTPS de un host permitido, sin usuario ni puerto propio. En @p target queda la URL.
    static bool validateTarget(const QString &rawUrl, QUrl &target);

private:
    QByteArray buffer_;
    QList<QHostAddress> candidates_;
    Done done_;
    QSslSocket socket_;
    QUrl target_;
    QTimer timeout_;

    FeedProxy(const QUrl &target, Done done, QObject *parent);

    void connectTo(const QList<QHostAddress> &addresses);
    void finish(const HttpResponse &response);
    HttpResponse parse() const;

private slots:
    void onConnected();
    void onDone();
    void onLookup(const QList<QHostAddress> &addresses);
};

#endif
