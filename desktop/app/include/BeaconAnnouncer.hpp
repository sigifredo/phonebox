

#ifndef BEACONANNOUNCER_HPP
#define BEACONANNOUNCER_HPP

// qt
#include <QByteArray>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>

class QUdpSocket;

/**
 * @brief Anuncia este PC en la red local para que un teléfono lo encuentre y pida emparejarse, con una baliza UDP multicast cada 2 s.
 *
 * El datagrama es `{"app":"phonebox","v":1,"name","port","fp"}` y se envía al grupo `239.255.42.100:45456` por cada interfaz con multicast (los routers no lo
 * reenvían). La baliza solo dice dónde conectar y la huella del certificado, que cualquiera puede leer al conectarse: no lleva ninguna clave. Quien la
 * reciba no puede fiarse de ella (otro equipo puede enviar una igual), así que el emparejamiento se confirma con un número que se compara en el PC.
 */
class BeaconAnnouncer : public QObject
{
    Q_OBJECT

public:
    BeaconAnnouncer(const QString &name, quint16 tcpPort, const QString &fingerprint, QObject *parent = nullptr);

    ~BeaconAnnouncer() override;

    static constexpr int IntervalMs = 2000;
    static constexpr int MaxDatagram = 512;
    static constexpr quint16 Port = 45456;

    /// @brief El datagrama que se anuncia.
    static QByteArray encode(const QString &name, quint16 tcpPort, const QString &fingerprint);

    /// @brief Cambia el puerto UDP; para pruebas, antes de start().
    void setUdpPort(quint16 port);

    /// @brief Empieza a anunciar. Devuelve el motivo si no pudo, o vacío.
    QString start();

    void stop();

private:
    QString fingerprint_;
    QSet<QString> groups_;
    QString name_;
    QUdpSocket *socket_ = nullptr;
    quint16 tcpPort_;
    QTimer timer_;
    quint16 udpPort_ = Port;

    void send();
};

#endif
