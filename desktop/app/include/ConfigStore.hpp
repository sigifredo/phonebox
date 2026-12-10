

#ifndef CONFIGSTORE_HPP
#define CONFIGSTORE_HPP

// qt
#include <QJsonArray>
#include <QJsonObject>
#include <QRecursiveMutex>
#include <QString>
#include <QStringList>

/**
 * @brief Los ajustes del agente: el mismo `config.json` que lee el agente .NET.
 *
 * El archivo admite comentarios y comas finales. Lo que falta se completa con los valores por defecto del sistema
 * (`config.default*.json`, embebidos), excepto `pages`, `shortcuts` y `rules`, que son solo del archivo. Las secciones que
 * este agente todavía no conoce se leen y se guardan sin cambios, para no borrar los ajustes de módulos que aún no existen.
 * Todos los métodos se pueden llamar desde cualquier hilo.
 */
class ConfigStore
{
public:
    /// @brief Páginas con las que empieza una instalación nueva (o una lista de páginas vacía).
    static const QStringList DefaultPages;

    /// @brief Columnas, filas y rejilla vertical de una página (`Catalog.cs`).
    static constexpr int Cols = 12;
    static constexpr int MaxRows = 18;
    static constexpr int UprightCols = 6;
    static constexpr int UprightRows = 12;

    explicit ConfigStore(const QString &path);

    /// @brief Ruta de `adb` elegida en los ajustes, o vacío para buscarlo.
    QString adbPath() const;

    /// @brief Los ajustes normalizados.
    QJsonObject get() const;

    /// @brief Serie del teléfono elegido en los ajustes, o vacío si usa cualquiera.
    QString deviceSerial() const;

    /// @brief Series de teléfonos que el agente no debe tocar.
    QStringList ignoredDeviceSerials() const;

    /// @brief Escribe el archivo de ajustes por defecto si no existe. true si lo creó.
    bool writeDefaultFile() const;

    /// @brief Si el teléfono con la serie @p serial es de este agente (USB sin ignorar, o el elegido por nombre).
    bool usesUsbDevice(const QString &serial) const;

    /// @brief Escribe en disco los tokens que se generaron, para que se mantengan entre reinicios.
    void persistGenerated();

    /// @brief Valida y guarda @p json. Devuelve el mensaje de error, o vacío si salió bien. Con @p expectedVersion, un archivo más nuevo se rechaza.
    QString save(const QByteArray &json, const QString &expectedVersion = {});

    /// @brief El atajo con ese id, o un objeto vacío.
    QJsonObject shortcut(const QString &id) const;

    /// @brief La parte que se envía al teléfono: nunca incluye comandos ni secretos.
    QJsonObject toPublic(bool standbyForPhone = false) const;

    /// @brief Sello de versión (hora de escritura del archivo en ticks de .NET, como texto) para que el teléfono note cambios.
    QString version() const;

    /// @brief true si @p header (X-Config-Version) nombra una versión distinta de la actual. Vacío o ilegible no es conflicto.
    bool versionConflict(const QString &header) const;

    /// @brief Un token aleatorio de 256 bits en base64 seguro para URLs.
    static QString newToken();

    /// @brief Texto en minúsculas ASCII con guiones, como los ids de páginas y widgets.
    static QString slug(const QString &text);

private:
    mutable QJsonObject config_;
    mutable QRecursiveMutex lock_;
    QString path_;
    mutable qint64 stamp_ = 0;

    void refresh() const;

    /// @brief Completa con los valores por defecto, arma las páginas desde las plantillas y deja ids únicos y tamaños dentro de la rejilla.
    static QJsonObject normalize(const QJsonObject &input);
};

#endif
