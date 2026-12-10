

#ifndef STATUSWINDOW_HPP
#define STATUSWINDOW_HPP

// own
#include <Agent.hpp>

// qt
#include <QLabel>
#include <QTimer>
#include <QWidget>

/**
 * @brief La ventana del agente: estado del teléfono, de `adb` y de los puertos, y accesos a la carpeta de ajustes, el archivo y el registro.
 *
 * Los ajustes completos (páginas, atajos, pantalla...) llegan a esta ventana en la etapa 3.
 */
class StatusWindow : public QWidget
{
    Q_OBJECT

public:
    explicit StatusWindow(Agent &agent, QWidget *parent = nullptr);

    /// @brief La muestra y la trae al frente.
    void present();

signals:
    /// @brief Pidieron la ventana de ajustes.
    void settingsRequested();

private:
    QLabel *adb_;
    Agent &agent_;
    QLabel *devices_;
    QLabel *phone_;
    QLabel *ports_;
    QTimer timer_;

private slots:
    void refresh();
};

#endif
