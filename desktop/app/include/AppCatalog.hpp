

#ifndef APPCATALOG_HPP
#define APPCATALOG_HPP

// qt
#include <QByteArray>
#include <QList>
#include <QString>

/**
 * @brief Las aplicaciones instaladas, para el widget «Todas las apps»: se listan por nombre, se abren por id (nunca por ruta) y tienen icono.
 *
 * Linux lee los archivos `.desktop`; macOS lista los `.app` de `/Applications`. Windows todavía no tiene implementación.
 */
class AppCatalog
{
public:
    struct App
    {
        QString binary;
        QString icon;
        QString id;
        QString name;
        QString path;
    };

    /// @brief El icono (PNG) de la app cuyo programa es @p process (el nombre del proceso, cortado a 15 caracteres por el kernel), o vacío.
    QByteArray iconForProcess(const QString &process);

    /// @brief El icono de la app como PNG, o vacío. Necesita la aplicación gráfica (QGuiApplication).
    QByteArray iconPng(const QString &id);

    /// @brief Las apps instaladas, ordenadas por nombre. Reescanea cada minuto.
    QList<App> list();

    /// @brief Abre la app @p id. Devuelve el motivo del fallo, o vacío si salió bien.
    QString open(const QString &id);

    /// @brief Lee el contenido de un `.desktop`; una app sin nombre, oculta o que no es una aplicación no cuenta.
    static App parseDesktop(const QString &path, const QString &text, const QString &language);

    /// @brief El programa que arranca una línea `Exec=` (sin carpeta ni argumentos); vacío si es un intérprete o un envoltorio, cuyo proceso no es la app.
    static QString programOf(const QString &exec);

    /// @brief true si este sistema sabe listar y abrir apps.
    static bool supported();

private:
    QList<App> apps_;
    qint64 scannedAt_ = 0;

    const App *find(const QString &id);
};

#endif
