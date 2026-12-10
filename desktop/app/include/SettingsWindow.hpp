

#ifndef SETTINGSWINDOW_HPP
#define SETTINGSWINDOW_HPP

// own
#include <Agent.hpp>
#include <SettingsPage.hpp>

// qt
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QWidget>

/**
 * @brief La ventana de ajustes: una barra lateral con las secciones y los botones de guardar y descartar.
 *
 * Trabaja sobre una copia de los ajustes y los guarda de una vez con `ConfigStore::save`, que valida y normaliza. Si el archivo cambió por fuera
 * mientras había cambios sin guardar, avisa en vez de pisarlo.
 */
class SettingsWindow : public QWidget
{
    Q_OBJECT

public:
    explicit SettingsWindow(Agent &agent, QWidget *parent = nullptr);

    /// @brief La muestra y la trae al frente.
    void present();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    Agent &agent_;
    bool dirty_ = false;
    QPushButton *discard_;
    QJsonObject draft_;
    QLabel *message_;
    QList<SettingsPage *> pages_;
    QPushButton *save_;
    QListWidget *sidebar_;
    QStackedWidget *stack_;
    QTimer timer_;
    QString version_;

    void add(SettingsPage *page);
    void reload();
    void showMessage(const QString &text);

private slots:
    void discard();
    void markDirty();
    void save();
};

#endif
