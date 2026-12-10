

#ifndef ADBREVERSE_HPP
#define ADBREVERSE_HPP

// own
#include <ConfigStore.hpp>
#include <UsbLink.hpp>

// qt
#include <QHash>
#include <QMutex>
#include <QSet>
#include <QStringList>
#include <QThread>

/**
 * @brief Mientras un teléfono está conectado por USB, mantiene la regla `adb reverse tcp:8765 tcp:<puerto USB>`.
 *
 * Así 127.0.0.1:8765 del teléfono llega al puerto USB de este agente. También lee la clave que genera la app, le entrega la
 * huella del certificado (ver UsbLink) y, al conectar un teléfono nuevo, lo despierta y abre el panel. Corre en su propio hilo
 * porque `adb` es un proceso externo.
 */
class AdbReverse : public QThread
{
    Q_OBJECT

public:
    AdbReverse(ConfigStore &config, UsbLink &usb, QObject *parent = nullptr);

    ~AdbReverse() override;

    /// @brief Lo que se repite cada 30 s si la app aún no entregó su clave, y cada 120 s para refrescarla.
    static constexpr qint64 KeyRefreshMs = 120000;

    static constexpr qint64 KeyRetryMs = 30000;

    /// @brief La actividad del panel en el teléfono.
    static const QString PanelActivity;

    /// @brief Ruta de `adb`, o vacío si no se encontró.
    QString adbPath() const;

    /// @brief Todos los dispositivos conectados, antes del filtro de `deviceSerial`.
    QStringList allDevices() const;

    bool connected() const;

    /// @brief Los teléfonos de este agente.
    QStringList devices() const;

    /// @brief Los conectados que aún no tienen la app PhoneBox.
    QStringList missingApp() const;

    /// @brief Texto de una línea con el estado, para la bandeja.
    QString status() const;

    /// @brief Pide que termine, quita las reglas que puso y espera.
    void stop();

signals:
    /// @brief Cambió la lista de teléfonos o el estado.
    void stateChanged();

protected:
    void run() override;

private:
    QString adbPath_;
    QStringList all_;
    QSet<QString> awake_;
    ConfigStore &config_;
    QStringList devices_;
    QHash<QString, qint64> keyTriedAt_;
    mutable QMutex lock_;
    QStringList missingApp_;
    QSet<QString> oldApp_;
    QSet<QString> reverseSet_;
    QSet<QString> seen_;
    QString status_;
    UsbLink &usb_;

    QString adb() const;
    bool hasOwnRule(const QString &list) const;
    void lightPanel(const QString &adb, const QString &device);
    void readKey(const QString &adb, const QString &device);
    void removeRules();
    void round();
    void setDevices(const QStringList &all, const QStringList &mine);
    void setStatus(const QString &status);
    QString targetRule() const;
};

#endif
