

#ifndef ADBCLIENT_HPP
#define ADBCLIENT_HPP

// qt
#include <QString>
#include <QStringList>

/**
 * @brief Encuentra `adb` y lo ejecuta con un tiempo límite.
 */
class AdbClient
{
public:
    /// @brief Resultado de un comando: lo que imprimió y si terminó bien.
    struct Result
    {
        int exitCode = -1;
        QString output;
        bool timedOut = false;

        bool ok() const { return !timedOut && exitCode == 0; }
    };

    static constexpr int TimeoutMs = 8000;

    AdbClient() = delete;

    /// @brief La ruta elegida en los ajustes si existe; si no, la primera de PATH y de los lugares habituales de cada sistema. Vacío si no hay.
    static QString find(const QString &configured);

    /// @brief Ejecuta `adb @p arguments`. Bloquea el hilo hasta que termina o vence @p timeoutMs.
    static Result run(const QString &adb, const QStringList &arguments, int timeoutMs = TimeoutMs);
};

#endif
