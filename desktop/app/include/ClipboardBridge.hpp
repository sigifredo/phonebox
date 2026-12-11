

#ifndef CLIPBOARDBRIDGE_HPP
#define CLIPBOARDBRIDGE_HPP

// own
#include <BridgeStream.hpp>

// qt
#include <QByteArray>
#include <QObject>
#include <QTimer>

// std
#include <functional>

/**
 * @brief Comparte el texto del portapapeles con los teléfonos emparejados, en los dos sentidos, mientras «Puente con el teléfono» lo permita.
 *
 * El texto vive solo en memoria y nunca se escribe en el registro. Lo que copia el usuario se publica en el `BridgeStream`; lo que llega de un
 * teléfono se pone en el portapapeles y se reparte a los demás teléfonos, sin devolverlo al que lo mandó ni a quien ya lo tenía.
 */
class ClipboardBridge : public QObject
{
    Q_OBJECT

public:
    /// @brief Qué pasó con un texto de un teléfono.
    enum class Result
    {
        Stored,
        Off,
        TooLarge,
        Failed
    };

    /// @brief @p enabled dice si el puente de portapapeles está encendido; se consulta en cada copia.
    ClipboardBridge(BridgeStream &stream, std::function<bool()> enabled, QObject *parent = nullptr);

    /// @brief Lo más que mueve el puente, en bytes UTF-8 (no caracteres).
    static constexpr int MaxBytes = 64 * 1024;

    /// @brief Texto de un teléfono: lo pone en este portapapeles y lo reparte a los demás.
    Result receiveFromPhone(const QString &text, const QString &device);

    /// @brief Pone @p text en el portapapeles para el usuario (un código de un mensaje) sin repartirlo a los teléfonos.
    bool writeLocalOnly(const QString &text);

private:
    std::function<bool()> enabled_;
    QByteArray lastReceived_;
    QTimer settle_;
    BridgeStream &stream_;

    static QByteArray hash(const QString &text);

private slots:
    void changed();
    void read();
};

#endif
