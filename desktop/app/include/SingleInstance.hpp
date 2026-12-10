

#ifndef SINGLEINSTANCE_HPP
#define SINGLEINSTANCE_HPP

// qt
#include <QLocalServer>
#include <QLockFile>
#include <QObject>

/**
 * @brief Una sola instancia por puerto: un segundo arranque avisa a la primera (que abre la página de ajustes) y termina.
 *
 * El cerrojo es un archivo (`QLockFile`, que detecta el de un proceso que murió) y el aviso va por un socket local: el nombre de
 * un `QLocalServer` no sirve de cerrojo porque Qt se lo quita a un servidor vivo.
 */
class SingleInstance : public QObject
{
    Q_OBJECT

public:
    explicit SingleInstance(int port, QObject *parent = nullptr);

    /// @brief true si esta es la primera instancia. Si ya hay otra le avisa y devuelve false; con @p waitMs espera a que la anterior termine (tras `--restart`).
    bool acquire(int waitMs = 0);

signals:
    /// @brief Un segundo arranque pidió abrir la página de ajustes.
    void activated();

private:
    QLockFile lock_;
    QString name_;
    QLocalServer server_;

    void notifyRunning();
};

#endif
