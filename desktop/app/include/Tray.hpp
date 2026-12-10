

#ifndef TRAY_HPP
#define TRAY_HPP

// own
#include <Agent.hpp>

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
    explicit Tray(Agent &agent, QObject *parent = nullptr);

    /// @brief true si el sistema tiene bandeja.
    static bool available();

    /// @brief Abre la página de ajustes en el navegador.
    void openSettings() const;

private slots:
    void refresh();

private:
    Agent &agent_;
    QAction *autostart_;
    QMenu menu_;
    QAction *status_;
    QTimer timer_;
    QSystemTrayIcon icon_;
};

#endif
