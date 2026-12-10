

#ifndef TRAY_HPP
#define TRAY_HPP

// own
#include <Agent.hpp>
#include <StatusWindow.hpp>

// qt
#include <QAction>
#include <QMenu>
#include <QObject>
#include <QSystemTrayIcon>
#include <QTimer>

/**
 * @brief El icono de la bandeja: estado de la conexión con el teléfono, abrir los ajustes, la carpeta de ajustes y el registro, iniciar con la sesión y salir.
 */
class Tray : public QObject
{
    Q_OBJECT

public:
    Tray(Agent &agent, StatusWindow &window, QObject *parent = nullptr);

    /// @brief true si el sistema tiene bandeja.
    static bool available();

private:
    Agent &agent_;
    QAction *autostart_;
    QSystemTrayIcon icon_;
    StatusWindow &window_;
    QMenu menu_;
    QAction *status_;
    QTimer timer_;

private slots:
    void refresh();
};

#endif
