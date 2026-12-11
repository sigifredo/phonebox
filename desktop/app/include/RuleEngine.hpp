

#ifndef RULEENGINE_HPP
#define RULEENGINE_HPP

// own
#include <MediaControl.hpp>
#include <PhoneBattery.hpp>

// qt
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTime>
#include <QTimer>

// std
#include <functional>
#include <optional>

class PushStore;

/**
 * @brief Las reglas de automatización (Ajustes › Reglas): cada segundo mira cada regla y, cuando su condición empieza a cumplirse, cambia el teléfono
 * de página, muestra un aviso, empuja un valor, ejecuta un atajo o muestra la pantalla de noche.
 *
 * Las reglas «mientras dure» deshacen su efecto cuando termina la condición: el teléfono vuelve a la página en que estaba y el valor empujado se quita.
 * La acción `night` no tiene evento propio: el teléfono muestra la pantalla de noche mientras la regla está en la lista de activas.
 */
class RuleEngine : public QObject
{
    Q_OBJECT

public:
    /// @brief Todo lo que las condiciones miran fuera del motor. Lo que falte (función vacía) hace que esa condición nunca se cumpla.
    struct Probes
    {
        std::function<QJsonArray()> batteries;
        std::function<QStringList()> cameraApps;
        std::function<QDateTime()> clock;
        std::function<double()> cpu;
        std::function<double()> cpuTemp;
        std::function<QString()> frontApp;
        std::function<double()> idleSeconds;
        std::function<std::optional<MediaControl::Snapshot>()> media;
        std::function<QStringList()> micApps;
        std::function<std::optional<PhoneBattery::Report>()> phone;
        std::function<QStringList()> processes;
    };

    /// @brief Lo que las acciones usan: los ajustes (`rules`), el almacén de valores y los atajos.
    struct Actions
    {
        std::function<QJsonArray()> rules;
        std::function<QString(const QString &)> runShortcut;
        std::function<std::optional<bool>(const QString &)> shortcutState;
    };

    RuleEngine(PushStore &push, Probes probes, Actions actions, QObject *parent = nullptr);

    /// @brief Una condición debe dejar de cumplirse tanto tiempo antes de que la regla termine, para que una condición que parpadea no la agite.
    static constexpr int ReleaseSec = 4;

    /// @brief Las acciones que el motor sabe hacer.
    static const QStringList &actions();

    /// @brief Los ids de las reglas cuya condición se cumple ahora (el teléfono conserva la página de una regla solo mientras sale aquí).
    QStringList active() const;

    /// @brief Si la regla se permite ahora por sus días y su horario.
    static bool allowed(const QJsonObject &rule, const QDateTime &now);

    /// @brief Compara un valor empujado: mayor, al menos, menor, como mucho un número, o igual o distinto a un texto (sin distinguir mayúsculas).
    static bool compare(const QJsonValue &data, const QString &op, const QString &arg);

    /// @brief Mira todas las reglas una vez (las pruebas lo llaman directamente).
    void evaluate();

    /// @brief «22:00-07:00» (puede cruzar la medianoche) o una hora suelta «08:30» (ese minuto).
    static bool inWindow(const QString &window, const QTime &now);

    /// @brief Días válidos de una lista («mon,tue»): los conocidos en orden de semana; vacío es todos los días.
    static QString normalizeDays(const QString &days);

    /// @brief true si @p day (1 = lunes ... 7 = domingo) está en @p days (vacío: todos).
    static bool onDay(const QString &days, int day);

    /// @brief Pausa todas las reglas @p minutes minutos (0 las reanuda). Las que se cumplen terminan ya y vuelven a actuar tras la pausa.
    void pause(int minutes);

    /// @brief Hasta cuándo están pausadas (ms Unix), o 0.
    qint64 pausedUntil() const;

    /// @brief «No se ha actualizado en N segundos»: se cumple si el valor es más viejo, o no está.
    static bool stale(const QString &key, qint64 valueAt, const QString &arg, qint64 nowMs, qint64 startedAtMs, QString &detail);

    /// @brief Hace la acción de la regla una vez, sin mirar su condición (el botón «Probar»).
    void test(const QJsonObject &rule);

    /// @brief Las condiciones que el motor sabe evaluar.
    static const QStringList &triggers();

private:
    /// @brief El estado de una regla.
    struct State
    {
        bool active = false;
        qint64 falseSince = 0;
        QJsonObject rule;
        QSet<QString> subjects;
        qint64 trueSince = 0;
    };

    Actions actions_;
    QStringList active_;
    QHash<QString, qint64> fired_;
    qint64 pausedUntil_ = 0;
    Probes probes_;
    PushStore &push_;
    qint64 startedAt_;
    QHash<QString, State> states_;
    QTimer timer_;

    bool check(const QJsonObject &rule, QString &detail) const;
    void doAction(const QJsonObject &rule, const QString &detail);
    static int sustainSec(const QJsonObject &rule);
    void undo(const QJsonObject &rule);
};

#endif
