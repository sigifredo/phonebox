

#ifndef CHARGEGUARD_HPP
#define CHARGEGUARD_HPP

// own
#include <PhoneBattery.hpp>

// qt
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTimer>

// std
#include <functional>
#include <optional>

/**
 * @brief Mantiene la batería del teléfono entre dos niveles (por ejemplo 50 y 80 %) para que un panel siempre enchufado no la gaste.
 *
 * Un teléfono no puede dejar de cargar sin ser root, así que se corta la corriente donde nace: con dos atajos (por ejemplo `uhubctl` en un
 * concentrador USB con puertos conmutables, o la línea de comandos de un enchufe inteligente). También puede cortarla con una entidad de Home Assistant (`method` = `ha`).
 */
class ChargeGuard : public QObject
{
    Q_OBJECT

public:
    /// @brief Lo que hace falta de fuera: los ajustes `charge`, ejecutar un atajo (devuelve el error) y la hora.
    struct Hooks
    {
        std::function<qint64()> clock;
        std::function<QJsonObject()> config;
        std::function<QString(const QString &)> runShortcut;
        std::function<std::optional<PhoneBattery::Report>()> report;
        /// @brief Enciende o apaga una entidad de Home Assistant (devuelve el error). Si falta, se usa la API REST de verdad.
        std::function<QString(const QString &entity, bool on)> homeAssistant;
    };

    explicit ChargeGuard(Hooks hooks, QObject *parent = nullptr);

    /// @brief Un comando de encender se repite como mucho cada tanto si el estado de carga del teléfono no lo sigue.
    static constexpr qint64 RetryMs = 10 * 60 * 1000;

    /// @brief Sin informe del teléfono durante tanto con la corriente cortada: se vuelve a encender por seguridad.
    static constexpr qint64 SilentMs = 10 * 60 * 1000;

    /// @brief Revisa la batería y actúa si hace falta (cada 30 s).
    void check();

    /// @brief Qué hacer ante una lectura: `on`, `off` o vacío (dejar la corriente como está).
    static QString decide(int min, int max, const std::optional<PhoneBattery::Report> &report, qint64 now, const QString &last, qint64 lastAt);

    /// @brief `{phone, power, switchedAt, error}`.
    QJsonObject status() const;

    /// @brief Cambia la corriente a mano (la prueba de los ajustes). Devuelve el error, o vacío.
    QString switchPower(const QString &action);

private:
    QString error_;
    Hooks hooks_;
    QString last_;
    qint64 lastAt_ = 0;
    QTimer timer_;

    QString switchCore(const QJsonObject &charge, const QString &action);
};

#endif
