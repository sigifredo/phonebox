

#ifndef CLAUDETRANSCRIPT_HPP
#define CLAUDETRANSCRIPT_HPP

// own
#include <SessionMonitor.hpp>

// qt
#include <QJsonObject>
#include <QList>
#include <QString>

/**
 * @brief Los últimos mensajes y pasos de una sesión de Claude Code, leídos de su archivo de conversación en este equipo, para la vista de detalle de una sesión
 * en el teléfono.
 *
 * Son los textos del usuario y las respuestas de Claude: solo se leen con «Mostrar la conversación en el teléfono» encendido y de una sesión que está corriendo.
 * Nada se guarda entre una petición y otra.
 */
class ClaudeTranscript
{
public:
    /// @brief Un mensaje del usuario o de Claude.
    struct Message
    {
        qint64 at = 0;
        QString role;
        QString text;
    };

    /// @brief Una herramienta que Claude usó o está usando.
    struct Step
    {
        qint64 at = 0;
        QString detail;
        bool running = false;
        QString tool;
    };

    /// @brief Lo que se muestra de una conversación.
    struct View
    {
        QList<Message> messages;
        QList<Step> steps;
    };

    ClaudeTranscript() = delete;

    static constexpr int MaxMessages = 30;
    static constexpr int MaxSteps = 12;
    static constexpr int MaxTextChars = 4000;

    /// @brief El archivo de conversación de @p sessionId bajo @p claudeDir, o vacío (un id con caracteres raros nunca se busca).
    static QString findFile(const QString &sessionId, const QString &claudeDir);

    /// @brief Lo que contesta `/api/work/conversation`: `{enabled:false}` con el ajuste apagado, y si no los mensajes y pasos de la sesión @p id si corre.
    static QJsonObject forPhone(bool enabled, const QList<SessionMonitor::Session> &running, const QString &id, const QString &claudeDir);

    /// @brief Interpreta las líneas del archivo de conversación.
    static View parse(const QList<QByteArray> &lines);

    /// @brief El nombre del programa que ejecuta un comando de shell (`git`, `npm`...), o vacío si no se puede decir con seguridad (sustituciones, comillas sin cerrar...).
    static QString program(const QString &command);

    /// @brief La vista de un archivo de conversación (el final de hasta 4 MB).
    static View read(const QString &path);
};

#endif
