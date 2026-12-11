

// own
#include <ClaudeTranscript.hpp>

// qt
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

namespace
{
    constexpr qint64 TailBytes = 4LL * 1024 * 1024;
    constexpr int MaxLineChars = 2 * 1024 * 1024;

    QString limit(const QString &text) { return text.size() > ClaudeTranscript::MaxTextChars ? text.left(ClaudeTranscript::MaxTextChars) + QStringLiteral("…") : text; }

    /// @brief El texto sin los avisos del sistema; vacío si no es algo que el usuario escribió.
    QString clean(const QString &input)
    {
        if (input.trimmed().isEmpty())
            return {};

        QString text = input;

        text.remove(QRegularExpression(QStringLiteral("<system-reminder>.*?</system-reminder>"), QRegularExpression::DotMatchesEverythingOption));
        text = text.trimmed();

        if (text.isEmpty() || text.startsWith(QStringLiteral("<local-command")) || text.startsWith(QStringLiteral("<command-")) || text.startsWith(QStringLiteral("<task-notification")) || text.startsWith(QStringLiteral("[Request interrupted")))
            return {};

        return limit(text);
    }

    qint64 millis(const QString &iso)
    {
        const QDateTime date = QDateTime::fromString(iso, Qt::ISODateWithMs);

        return date.isValid() ? date.toMSecsSinceEpoch() : 0;
    }

    /// @brief El nombre de archivo que muestra un paso de edición o lectura, nunca la ruta (que nombra la carpeta del usuario).
    QString stepDetail(const QString &tool, const QJsonObject &input)
    {
        if (input.isEmpty())
            return {};

        if (tool == QLatin1String("Edit") || tool == QLatin1String("MultiEdit") || tool == QLatin1String("Write") || tool == QLatin1String("Read") || tool == QLatin1String("NotebookEdit"))
        {
            QString file = input.value(QStringLiteral("file_path")).toString();

            if (file.isEmpty())
                file = input.value(QStringLiteral("notebook_path")).toString();

            while (file.endsWith(QLatin1Char('/')) || file.endsWith(QLatin1Char('\\')))
                file.chop(1);

            return file.section(QRegularExpression(QStringLiteral("[/\\\\]")), -1);
        }

        if (tool == QLatin1String("Bash"))
            return ClaudeTranscript::program(input.value(QStringLiteral("command")).toString());

        if (tool == QLatin1String("WebFetch"))
        {
            const QUrl url(input.value(QStringLiteral("url")).toString());

            return url.isValid() && !url.scheme().isEmpty() ? url.host() : QString();
        }

        return {};
    }

    struct Word
    {
        bool plain = true;
        int prefix = 0;
        QString text;
    };

    // NOMBRE=valor, donde el nombre y el «=» se escribieron tal cual (un «NOMBRE=valor» entre comillas es el nombre de un programa).
    bool isAssignment(const QString &word, int plainPrefix)
    {
        const qsizetype eq = word.indexOf(QLatin1Char('='));

        if (eq <= 0 || eq >= plainPrefix || word[0].isDigit())
            return false;

        for (qsizetype i = 0; i < eq; ++i)
            if (!word[i].isLetterOrNumber() && word[i] != QLatin1Char('_'))
                return false;

        return true;
    }
} // namespace

QString ClaudeTranscript::findFile(const QString &sessionId, const QString &claudeDir)
{
    if (!QRegularExpression(QStringLiteral("^[A-Za-z0-9-]{8,64}$")).match(sessionId).hasMatch())
        return {};

    const QDir projects(claudeDir + QStringLiteral("/projects"));

    for (const QString &folder : projects.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
    {
        const QString path = projects.filePath(folder + QLatin1Char('/') + sessionId + QStringLiteral(".jsonl"));

        if (QFile::exists(path))
            return path;
    }

    return {};
}

QJsonObject ClaudeTranscript::forPhone(bool enabled, const QList<SessionMonitor::Session> &running, const QString &id, const QString &claudeDir)
{
    if (!enabled)
        return QJsonObject{{"enabled", false}};

    const QString prefix = QStringLiteral("claude:");
    View view;

    // Solo una sesión que está corriendo: la conversación de una que terminó no se ofrece.
    for (const SessionMonitor::Session &session : running)
    {
        if (session.id == id && session.tool == QLatin1String("claude") && id.startsWith(prefix))
        {
            const QString file = findFile(id.mid(prefix.size()), claudeDir);

            if (!file.isEmpty())
                view = read(file);

            break;
        }
    }

    QJsonArray messages;
    QJsonArray steps;

    for (const Message &message : view.messages)
        messages.append(QJsonObject{{"role", message.role}, {"text", message.text}, {"at", static_cast<double>(message.at)}});

    for (const Step &step : view.steps)
        steps.append(QJsonObject{{"tool", step.tool}, {"detail", step.detail.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(step.detail)}, {"at", static_cast<double>(step.at)}, {"running", step.running}});

    return QJsonObject{{"enabled", true}, {"messages", messages}, {"steps", steps}};
}

ClaudeTranscript::View ClaudeTranscript::parse(const QList<QByteArray> &lines)
{
    struct PendingStep
    {
        qint64 at = 0;
        QString detail;
        QString id;
        QString tool;
    };

    View view;
    QList<PendingStep> steps;
    QSet<QString> pending;
    int anonymous = 0;

    const auto addUser = [&view, &pending](const QString &raw, qint64 at) {
        const QString text = clean(raw);

        if (text.isEmpty())
            return;

        view.messages.append({at, QStringLiteral("user"), text});
        // Un mensaje nuevo significa que el turno anterior terminó, deje lo que deje sin contestar.
        pending.clear();
    };

    const auto addAssistant = [&view](const QString &raw, qint64 at) {
        const QString text = clean(raw);

        if (text.isEmpty())
            return;

        // Claude Code escribe cada bloque de una respuesta como un registro: se muestran como un solo mensaje.
        if (!view.messages.isEmpty() && view.messages.last().role == QLatin1String("assistant"))
            view.messages.last().text = limit(view.messages.last().text + QStringLiteral("\n\n") + text);
        else
            view.messages.append({at, QStringLiteral("assistant"), limit(text)});
    };

    for (const QByteArray &line : lines)
    {
        if (line.isEmpty() || line.size() > MaxLineChars)
            continue;

        const bool isUser = line.contains("\"user\"");

        if (!isUser && !line.contains("\"assistant\""))
            continue;

        // Un renglón que se está escribiendo todavía no es JSON válido: se salta.
        const QJsonObject record = QJsonDocument::fromJson(line).object();
        const QString type = record.value(QStringLiteral("type")).toString();

        if ((type != QLatin1String("user") && type != QLatin1String("assistant")) || record.value(QStringLiteral("isSidechain")).toBool())
            continue;

        const QJsonObject message = record.value(QStringLiteral("message")).toObject();
        const QJsonValue content = message.value(QStringLiteral("content"));

        if (content.isUndefined())
            continue;

        const qint64 at = millis(record.value(QStringLiteral("timestamp")).toString());
        const bool meta = record.value(QStringLiteral("isMeta")).toBool();

        if (content.isString())
        {
            if (type == QLatin1String("user") && !meta)
                addUser(content.toString(), at);

            continue;
        }

        for (const QJsonValue &value : content.toArray())
        {
            const QJsonObject block = value.toObject();
            const QString kind = block.value(QStringLiteral("type")).toString();

            if (kind == QLatin1String("text") && type == QLatin1String("user") && !meta)
            {
                addUser(block.value(QStringLiteral("text")).toString(), at);
            }
            else if (kind == QLatin1String("text") && type == QLatin1String("assistant"))
            {
                addAssistant(block.value(QStringLiteral("text")).toString(), at);
            }
            else if (kind == QLatin1String("image") && type == QLatin1String("user") && !meta)
            {
                addUser(QStringLiteral("[image]"), at);
            }
            else if (kind == QLatin1String("tool_use") && type == QLatin1String("assistant") && !block.value(QStringLiteral("name")).toString().isEmpty())
            {
                const QString tool = block.value(QStringLiteral("name")).toString();
                QString id = block.value(QStringLiteral("id")).toString();

                if (id.isEmpty())
                    id = QStringLiteral("anon-%1").arg(anonymous++);

                steps.append({at, stepDetail(tool, block.value(QStringLiteral("input")).toObject()), id, tool});
                pending.insert(id);
            }
            else if (kind == QLatin1String("tool_result") && type == QLatin1String("user"))
            {
                pending.remove(block.value(QStringLiteral("tool_use_id")).toString());
            }
        }
    }

    while (view.messages.size() > MaxMessages)
        view.messages.removeFirst();

    while (steps.size() > MaxSteps)
        steps.removeFirst();

    for (const PendingStep &step : steps)
        view.steps.append({step.at, step.detail, pending.contains(step.id), step.tool});

    return view;
}

QString ClaudeTranscript::program(const QString &command)
{
    if (command.trimmed().isEmpty())
        return {};

    QList<QList<Word>> segments{{}};
    QString text;
    bool plain = true;
    int prefix = 0;
    bool inWord = false;
    QChar quote;

    const auto taint = [&] {
        if (plain)
        {
            prefix = static_cast<int>(text.size());
            plain = false;
        }
    };

    const auto endWord = [&] {
        if (inWord)
            segments.last().append({plain, plain ? static_cast<int>(text.size()) : prefix, text});

        text.clear();
        plain = true;
        prefix = 0;
        inWord = false;
    };

    for (qsizetype i = 0; i < command.size(); ++i)
    {
        const QChar c = command[i];

        if (!quote.isNull())
        {
            if (c == quote)
            {
                quote = QChar();
            }
            else if (c == QLatin1Char('\\') && quote == QLatin1Char('"') && i + 1 < command.size())
            {
                text.append(command[++i]);
            }
            // Dentro de comillas dobles una sustitución sigue corriendo y sus propias comillas cerrarían estas: no hay forma de saber qué es qué.
            else if (quote == QLatin1Char('"') && (c == QLatin1Char('`') || (c == QLatin1Char('$') && i + 1 < command.size() && (command[i + 1] == QLatin1Char('(') || command[i + 1] == QLatin1Char('{')))))
            {
                return {};
            }
            else
            {
                text.append(c);
            }

            continue;
        }

        if (c == QLatin1Char('\'') || c == QLatin1Char('"'))
        {
            taint();
            quote = c;
            inWord = true;
        }
        else if (c == QLatin1Char('\\'))
        {
            taint();
            inWord = true;

            if (i + 1 < command.size())
                text.append(command[++i]);
        }
        else if (c == QLatin1Char('`'))
        {
            return {}; // sustitución de comandos: lo que lleva no se distingue de un programa
        }
        else if (c == QLatin1Char('$') && i + 1 < command.size() && (command[i + 1] == QLatin1Char('(') || command[i + 1] == QLatin1Char('{')))
        {
            return {}; // $( ) y ${ }, también $(( ))
        }
        else if (c == QLatin1Char('$'))
        {
            taint();
            inWord = true;
            text.append(c);
        }
        else if (c == QLatin1Char('(') && inWord && !text.isEmpty() && text.back() == QLatin1Char('='))
        {
            return {}; // una asignación de lista, NOMBRE=(a b): sus valores no son programas
        }
        else if (c == QLatin1Char(' ') || c == QLatin1Char('\t') || c == QLatin1Char('(') || c == QLatin1Char(')') || c == QLatin1Char('{') || c == QLatin1Char('}'))
        {
            endWord();
        }
        else if (c == QLatin1Char(';') || c == QLatin1Char('&') || c == QLatin1Char('|') || c == QLatin1Char('\n'))
        {
            endWord();

            if (!segments.last().isEmpty())
                segments.append(QList<Word>());
        }
        else
        {
            text.append(c);
            inWord = true;
        }
    }

    if (!quote.isNull())
        return {}; // una comilla sin cerrar: no hay forma de saber qué es un comando

    endWord();

    // Palabras que empiezan una línea sin decir qué ejecuta.
    static const QSet<QString> skipped = {"cd", "export", "set", "unset", "source", "for", "if", "while", "do", "then", "else", "time", "sudo", "env", "rtk"};
    // Palabras tras las cuales el resto del tramo es una lista de argumentos o la cabecera de un bucle, nunca el programa.
    static const QSet<QString> skipSegment = {"cd", "export", "set", "unset", "source", "for", "if", "while"};

    for (const QList<Word> &segment : segments)
    {
        for (const Word &word : segment)
        {
            if (isAssignment(word.text, word.prefix))
                continue; // VAR=valor antes del comando

            if (skipped.contains(word.text))
            {
                if (skipSegment.contains(word.text))
                    break;

                continue;
            }

            if (word.text.startsWith(QLatin1Char('-')))
                return {}; // una opción de un envoltorio (time -f.., sudo -u ..): no hay nada que nombrar

            if (!word.plain || word.text.isEmpty() || word.text.size() > 40)
                return {};

            for (const QChar ch : word.text)
                if (!ch.isLetterOrNumber() && ch != QLatin1Char('-') && ch != QLatin1Char('_') && ch != QLatin1Char('.') && ch != QLatin1Char('/'))
                    return {};

            const QString name = word.text.section(QLatin1Char('/'), -1);

            return name.isEmpty() ? word.text : name;
        }
    }

    return {};
}

ClaudeTranscript::View ClaudeTranscript::read(const QString &path)
{
    QFile file(path);

    if (!file.open(QIODevice::ReadOnly))
        return {};

    const qint64 start = qMax<qint64>(0, file.size() - TailBytes);

    file.seek(start);

    QList<QByteArray> lines = file.readAll().split('\n');

    // Tras un salto, la primera línea está cortada.
    if (start > 0 && !lines.isEmpty())
        lines.removeFirst();

    return parse(lines);
}
