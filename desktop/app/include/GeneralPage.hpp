

#ifndef GENERALPAGE_HPP
#define GENERALPAGE_HPP

// own
#include <SettingsPage.hpp>

// qt
#include <QCheckBox>
#include <QLineEdit>
#include <QPlainTextEdit>

/**
 * @brief General: inicio con la sesión, `adb` y qué teléfonos USB usa el agente.
 */
class GeneralPage : public SettingsPage
{
    Q_OBJECT

public:
    explicit GeneralPage(QWidget *parent = nullptr);

    void load(const QJsonObject &config) override;
    void store(QJsonObject &config) const override;
    QString title() const override;

private:
    QLineEdit *adbPath_;
    QCheckBox *autostart_;
    QLineEdit *deviceSerial_;
    QPlainTextEdit *ignored_;
    QCheckBox *nvidia_;
};

#endif
