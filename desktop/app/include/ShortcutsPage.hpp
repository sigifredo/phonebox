

#ifndef SHORTCUTSPAGE_HPP
#define SHORTCUTSPAGE_HPP

// own
#include <SettingsPage.hpp>

// qt
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>

/**
 * @brief Atajos: las teclas de la pantalla del teléfono. Lista con alta, baja, orden y copia, y un formulario por atajo.
 *
 * El teléfono solo manda el id del atajo; el comando vive solo en el archivo de ajustes.
 */
class ShortcutsPage : public SettingsPage
{
    Q_OBJECT

public:
    explicit ShortcutsPage(QWidget *parent = nullptr);

    void load(const QJsonObject &config) override;
    void store(QJsonObject &config) const override;
    QString title() const override;

    /// @brief Un id nuevo a partir de @p label que no esté en @p taken: `mi-atajo`, `mi-atajo-2`...
    static QString uniqueId(const QString &label, const QStringList &taken);

private:
    QLineEdit *args_;
    QLabel *argsLabel_;
    QLineEdit *cmd_;
    QLabel *cmdLabel_;
    QPushButton *color_;
    QLineEdit *cwd_;
    QLineEdit *icon_;
    QComboBox *iconSize_;
    QList<QJsonObject> items_;
    QLineEdit *label_;
    QListWidget *list_;
    bool loading_ = false;
    QComboBox *longPress_;
    QDoubleSpinBox *max_;
    QDoubleSpinBox *min_;
    QLineEdit *offArgs_;
    QLineEdit *offCmd_;
    QLineEdit *stateKey_;
    QDoubleSpinBox *step_;
    QPlainTextEdit *steps_;
    QLabel *testResult_;
    QCheckBox *toggle_;
    QComboBox *type_;
    QCheckBox *useValue_;

    QJsonObject *current();
    QStringList ids() const;
    void refreshList(int select);
    void syncForm();

private slots:
    void add();
    void duplicate();
    void edited();
    void move(int step);
    void remove();
    void select(int row);
    void test();
};

#endif
