

#ifndef PHONEBATTERY_HPP
#define PHONEBATTERY_HPP

// qt
#include <QJsonValue>
#include <QString>

// std
#include <optional>

/**
 * @brief La última carga que informó el teléfono (`POST /api/phone/battery`, cada 30 s por USB o Wi-Fi). La usan la protección de carga y las reglas.
 */
class PhoneBattery
{
public:
    /// @brief Qué informó el teléfono. @p source: `usb`, `ac`, `wireless` o vacío; @p usb: su vista del enlace USB, o vacío.
    struct Report
    {
        qint64 at = 0;
        int level = 0;
        bool plugged = false;
        QString source;
        double temp = -1;
        QString usb;
    };

    /// @brief Cuánto vale un informe en una regla: el panel manda uno cada 30 s mientras funciona.
    static constexpr qint64 FreshMs = 180000;

    /// @brief El último informe, o nada.
    static std::optional<Report> last();

    /// @brief `{level, plugged, temp, at, source, usb}` o `null`.
    static QJsonValue json();

    /// @brief Guarda un informe. @p temp negativo: sin dato.
    static void report(int level, bool plugged, double temp, const QString &source, const QString &usb);

    /// @brief Olvida el informe (las pruebas).
    static void reset();
};

#endif
