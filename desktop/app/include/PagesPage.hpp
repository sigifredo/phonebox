

#ifndef PAGESPAGE_HPP
#define PAGESPAGE_HPP

// own
#include <OptionsForm.hpp>
#include <PageCanvas.hpp>
#include <SettingsPage.hpp>

// qt
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>

/**
 * @brief Páginas: las pantallas del teléfono. Una lista de páginas, el lienzo para colocar sus widgets y las opciones del widget elegido.
 */
class PagesPage : public SettingsPage
{
    Q_OBJECT

public:
    explicit PagesPage(QWidget *parent = nullptr);

    void load(const QJsonObject &config) override;
    void store(QJsonObject &config) const override;
    QString title() const override;

private:
    QPushButton *addWidget_;
    PageCanvas *canvas_;
    QCheckBox *enabled_;
    QLineEdit *icon_;
    QSpinBox *idle_;
    QComboBox *kinds_;
    QListWidget *list_;
    bool loading_ = false;
    QLabel *message_;
    OptionsForm *options_;
    QList<OptionsForm::Entry> pageEntries_;
    QList<QJsonObject> pages_;
    QPushButton *removeWidget_;
    QList<OptionsForm::Entry> shortcutEntries_;
    QLineEdit *titleEdit_;
    QCheckBox *upright_;

    QJsonObject *current();
    void refreshList(int selectRow);
    void showOptions(int widget);
    void syncForm();
    void syncWidgets();

private slots:
    void addBlank();
    void addTemplate(int index);
    void duplicate();
    void edited();
    void move(int step);
    void remove();
    void select(int row);
};

#endif
