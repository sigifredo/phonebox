

#ifndef CLIPBOARDHISTORY_HPP
#define CLIPBOARDHISTORY_HPP

// qt
#include <QJsonArray>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QString>

// std
#include <functional>

/**
 * @brief Los últimos textos copiados en el equipo, para que el teléfono pueda volver a poner uno.
 *
 * Solo se guarda mientras un widget «Historial del portapapeles» de una página activa tiene «Recordar» encendido; al apagarlo (o quitar el
 * widget) la lista se olvida. Los textos viven solo en memoria: nunca se escriben en disco ni en el registro.
 */
class ClipboardHistory : public QObject
{
    Q_OBJECT

public:
    /// @brief Un texto copiado.
    struct Item
    {
        qint64 at = 0;
        int chars = 0;
        int id = 0;
        QString text;
    };

    /// @brief Qué pasó al volver a poner un texto: hecho, ya no existe o el portapapeles no se pudo escribir.
    enum class Use
    {
        Done,
        Gone,
        Busy
    };

    /// @brief @p recording dice si hay un widget que permite recordar; se consulta en cada copia.
    explicit ClipboardHistory(std::function<bool()> recording, QObject *parent = nullptr);

    static constexpr int MaxChars = 20000;
    static constexpr int MaxItems = 10;

    /// @brief Lo que el teléfono ve de cada texto: el principio, suficiente para reconocerlo.
    static constexpr int ShownChars = 300;

    /// @brief Añade @p text arriba; un texto igual que ya estaba sube en vez de repetirse. Devuelve la lista nueva.
    static QList<Item> add(const QList<Item> &items, const QString &text, int id, qint64 at);

    void clear();

    /// @brief Los textos, recortados a `ShownChars`.
    QJsonArray snapshot();

    /// @brief Pone el texto @p id en el portapapeles.
    Use use(int id);

private:
    QList<Item> items_;
    QMutex lock_;
    int nextId_ = 1;
    std::function<bool()> recording_;

private slots:
    void changed();
};

#endif
