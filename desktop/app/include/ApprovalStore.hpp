

#ifndef APPROVALSTORE_HPP
#define APPROVALSTORE_HPP

// qt
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>

// std
#include <functional>

class PushStore;

/**
 * @brief Los permisos que un agente de programación con IA (Claude Code...) pide y que el teléfono puede contestar.
 *
 * El gancho del agente envía la solicitud y espera; el teléfono muestra Permitir / Denegar y devuelve su decisión. Si no hay teléfono, o nadie contesta a
 * tiempo, la solicitud termina sin decisión y el agente pregunta en su propia ventana como siempre. La decisión de quien contesta se valida aquí: el
 * teléfono solo presenta lo que este almacén decide.
 */
class ApprovalStore : public QObject
{
    Q_OBJECT

public:
    /// @brief Una respuesta posible de una pregunta.
    struct Option
    {
        QString description;
        QString label;
        QString value;
    };

    /// @brief Lo que el teléfono muestra de una solicitud.
    struct Approval
    {
        bool always = false;
        qint64 alwaysNotBefore = 0;
        QString alwaysPattern;
        qint64 createdAt = 0;
        QString cwd;
        bool custom = false;
        QString description;
        QString detail;
        qint64 expiresAt = 0;
        bool highRisk = false;
        QString id;
        QString kind = QStringLiteral("permission");
        QList<Option> options;
        QString project;
        bool reply = false;
        QString session;
        QString source;
        QString tool;
    };

    /// @brief Recibe la decisión (`allow`, `deny`, `always`, una respuesta) o vacío si no hubo ninguna.
    using Answer = std::function<void(const QString &)>;

    explicit ApprovalStore(PushStore &push, QObject *parent = nullptr);

    /// @brief La hora del agente en milisegundos: el teléfono corrige su cuenta atrás con la diferencia entre este reloj y el suyo.
    qint64 agentNow() const;

    /// @brief Muestra @p approval en el teléfono; @p answer se llama una sola vez, con la decisión o vacío. Devuelve el id, o vacío si ya vencía.
    QString ask(const Approval &approval, Answer answer);

    /// @brief La solicitud se canceló (el gancho se cerró porque el usuario contestó en la terminal): termina sin decisión.
    void cancel(const QString &id);

    /// @brief La decisión del teléfono. false si la solicitud ya no existe, venció o la respuesta no es una que esa tarjeta acepte.
    bool decide(const QString &id, const QString &decision, const QString &value, qint64 nowMs);

    /// @brief Las solicitudes en el formato del teléfono: `{items, now}`.
    QJsonObject json() const;

    /// @brief Nuevo identificador de seis bytes en hexadecimal.
    static QString newId();

    /// @brief Cuántas solicitudes esperan.
    int pending() const;

    /// @brief Una solicitud en el formato del teléfono.
    static QJsonObject toJson(const Approval &approval);

    /// @brief El agente siguió sin el teléfono (el usuario contestó en su ventana): sus tarjetas se van ya. Con @p tool y @p detail, solo la de esa
    /// solicitud; sin ellos, todas las de la sesión salvo las tituladas @p exceptTool. Devuelve cuántas se retiraron.
    int withdraw(const QString &source, const QString &session, const QString &tool = {}, const QString &detail = {}, const QString &exceptTool = {});

private:
    struct Entry
    {
        Approval approval;
        Answer answer;
    };

    QHash<QString, Entry> entries_;
    PushStore &push_;

    void finish(const QString &id, const QString &result);
};

#endif
