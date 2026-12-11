

#ifndef CONNECTIONPAGE_HPP
#define CONNECTIONPAGE_HPP

// own
#include <Agent.hpp>
#include <QrView.hpp>
#include <SettingsPage.hpp>
#include <WifiAdb.hpp>

// qt
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>

/**
 * @brief Conexión: USB y Wi-Fi, las claves, y el emparejamiento de un teléfono con un código y un QR.
 */
class ConnectionPage : public SettingsPage
{
    Q_OBJECT

public:
    explicit ConnectionPage(Agent &agent, QWidget *parent = nullptr);

    void load(const QJsonObject &config) override;
    void store(QJsonObject &config) const override;
    QString title() const override;

private:
    QLineEdit *adbAddress_;
    QLineEdit *adbCode_;
    QLabel *adbMessage_;
    Agent &agent_;
    QLabel *check_;
    qint64 claimsAtStart_ = 0;
    QCheckBox *discoverable_;
    QLabel *expires_;
    qint64 expiresAt_ = 0;
    QLabel *hosts_;
    QString lanToken_;
    QLabel *link_;
    QPushButton *pair_;
    qint64 pairAttempt_ = 0;
    QSpinBox *port_;
    QrView *qr_;
    QLabel *restart_;
    QPushButton *restartButton_;
    QLabel *state_;
    QTimer timer_;
    QLabel *tokenLabel_;
    QLabel *usb_;
    QLabel *webhookLabel_;
    QString webhookToken_;
    QCheckBox *wifi_;
    WifiAdb wifiAdb_;

    void adbResult(const WifiAdb::Outcome &outcome);
    void cancelPairing();
    void startPairing();

private slots:
    void refresh();
};

#endif
