

#ifndef WIFIADB_HPP
#define WIFIADB_HPP

// qt
#include <QHostAddress>
#include <QObject>
#include <QProcess>
#include <QString>

// std
#include <functional>

class ConfigStore;

/**
 * @brief Empareja y conecta un teléfono por la depuración inalámbrica de Android: `adb pair <ip:puerto>` (con el código de seis cifras) y `adb connect <ip:puerto>`.
 *
 * Solo acepta direcciones de la red local o de Tailscale. El código viaja por la entrada estándar de adb, no en su línea de comandos. De la salida de adb solo se
 * registra el tipo de fallo, nunca su texto.
 */
class WifiAdb : public QObject
{
    Q_OBJECT

public:
    /// @brief Cómo terminó una petición: `kind` vacío si salió bien o el tipo de fallo (`address`, `code`, `adb`, `busy`, `wrongCode`, `unreachable`, `notPaired`, `pairFailed`, `connectFailed`).
    struct Outcome
    {
        QString kind;
        bool ok() const { return kind.isEmpty(); }
    };

    explicit WifiAdb(const ConfigStore &config, QObject *parent = nullptr);

    static constexpr int TimeoutMs = 15000;

    /// @brief El tipo de fallo de `adb connect` a partir de su salida, o vacío si conectó.
    static QString connectFailure(const QString &output);

    /// @brief Conecta con @p address; @p done se llama una vez.
    void connectTo(const QString &address, std::function<void(Outcome)> done);

    /// @brief La frase que explica un tipo de fallo, en el idioma de la interfaz.
    static QString describe(const QString &kind);

    /// @brief true si @p code son exactamente seis cifras.
    static bool isCode(const QString &code);

    /// @brief true si @p ip es de la red local (privada, enlace local, loopback) o de Tailscale (100.64.0.0/10).
    static bool isLocalNetwork(const QHostAddress &ip);

    /// @brief Empareja con @p address usando @p code; @p done se llama una vez.
    void pair(const QString &address, const QString &code, std::function<void(Outcome)> done);

    /// @brief El tipo de fallo de `adb pair` a partir de su salida, o vacío si emparejó.
    static QString pairFailure(const QString &output);

    /// @brief Normaliza @p value a `ip:puerto` si es una dirección válida de la red local; en otro caso devuelve false.
    static bool parseEndpoint(const QString &value, QString &address);

private:
    bool busy_ = false;
    const ConfigStore &config_;

    void run(bool pairing, const QString &address, const QString &code, std::function<void(Outcome)> done);
};

#endif
