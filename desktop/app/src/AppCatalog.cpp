

// own
#include <AppCatalog.hpp>

// qt
#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QLocale>
#include <QProcess>
#include <QStandardPaths>

namespace
{
    constexpr qint64 RescanMs = 60000;

    QString idOf(const QString &path) { return QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex().left(16)); }
} // namespace

QByteArray AppCatalog::iconPng(const QString &id)
{
    const App *app = find(id);

    if (!app || app->icon.isEmpty())
        return {};

    const QIcon icon = QFileInfo(app->icon).isAbsolute() ? QIcon(app->icon) : QIcon::fromTheme(app->icon);

    if (icon.isNull())
        return {};

    QByteArray bytes;
    QBuffer buffer(&bytes);

    buffer.open(QIODevice::WriteOnly);
    icon.pixmap(64, 64).save(&buffer, "PNG");

    return bytes;
}

QList<AppCatalog::App> AppCatalog::list()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (scannedAt_ != 0 && now - scannedAt_ < RescanMs)
        return apps_;

    scannedAt_ = now;
    apps_.clear();

#if defined(Q_OS_LINUX)
    const QString language = QLocale::system().name().section(QLatin1Char('_'), 0, 0);
    QSet<QString> seen;

    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
        for (const QFileInfo &file : QDir(dir).entryInfoList({QStringLiteral("*.desktop")}, QDir::Files))
        {
            // Una app instalada en dos carpetas cuenta una vez: gana la primera (la del usuario).
            if (seen.contains(file.fileName()))
                continue;

            seen.insert(file.fileName());

            QFile handle(file.absoluteFilePath());

            if (!handle.open(QIODevice::ReadOnly))
                continue;

            const App app = parseDesktop(file.absoluteFilePath(), QString::fromUtf8(handle.readAll()), language);

            if (!app.name.isEmpty())
                apps_.append(app);
        }
#elif defined(Q_OS_MACOS)
    for (const QFileInfo &bundle : QDir(QStringLiteral("/Applications")).entryInfoList({QStringLiteral("*.app")}, QDir::Dirs))
        apps_.append(App{QString(), idOf(bundle.absoluteFilePath()), bundle.completeBaseName(), bundle.absoluteFilePath()});
#endif

    std::sort(apps_.begin(), apps_.end(), [](const App &a, const App &b) { return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0; });

    return apps_;
}

QString AppCatalog::open(const QString &id)
{
    if (!supported())
        return QStringLiteral("Opening apps is supported on macOS and Linux only");

    const App *app = find(id);

    if (!app)
        return QStringLiteral("Unknown app");

    if (!QFileInfo::exists(app->path))
        return QStringLiteral("%1 is no longer installed").arg(app->name);

    // El archivo del lanzador como un único argumento: `gio` o `open` ejecutan su propia línea, sin shell y sin nada de la petición.
#if defined(Q_OS_MACOS)
    return QProcess::startDetached(QStringLiteral("open"), {app->path}) ? QString() : QStringLiteral("%1 could not be started").arg(app->name);
#else
    return QProcess::startDetached(QStringLiteral("gio"), {QStringLiteral("launch"), app->path}) ? QString() : QStringLiteral("%1 could not be started").arg(app->name);
#endif
}

AppCatalog::App AppCatalog::parseDesktop(const QString &path, const QString &text, const QString &language)
{
    App app;
    bool inEntry = false;
    bool hidden = false;
    bool isApplication = false;
    QString generic;
    QString localized;

    for (const QString &raw : text.split(QLatin1Char('\n')))
    {
        const QString line = raw.trimmed();

        if (line.startsWith(QLatin1Char('[')))
        {
            inEntry = line == QLatin1String("[Desktop Entry]");

            continue;
        }

        const int equals = line.indexOf(QLatin1Char('='));

        if (!inEntry || equals < 0 || line.startsWith(QLatin1Char('#')))
            continue;

        const QString key = line.left(equals).trimmed();
        const QString value = line.mid(equals + 1).trimmed();

        if (key == QLatin1String("Type"))
            isApplication = value == QLatin1String("Application");
        else if (key == QLatin1String("Name"))
            generic = value;
        else if (key == QStringLiteral("Name[%1]").arg(language))
            localized = value;
        else if (key == QLatin1String("Icon"))
            app.icon = value;
        else if ((key == QLatin1String("NoDisplay") || key == QLatin1String("Hidden")) && value == QLatin1String("true"))
            hidden = true;
    }

    if (!isApplication || hidden)
        return {};

    app.name = localized.isEmpty() ? generic : localized;
    app.path = path;
    app.id = idOf(path);

    return app;
}

bool AppCatalog::supported()
{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    return true;
#else
    return false;
#endif
}

const AppCatalog::App *AppCatalog::find(const QString &id)
{
    list();

    for (const App &app : apps_)
        if (app.id == id)
            return &app;

    return nullptr;
}
