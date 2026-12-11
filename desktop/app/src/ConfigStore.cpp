

// own
#include <AppPaths.hpp>
#include <ConfigStore.hpp>
#include <LooseJson.hpp>

// qt
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QMutexLocker>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>

#define CLASS_NAME "ConfigStore"
#define PHONEBOX_WARNING() qWarning().noquote() << "[" CLASS_NAME "]"

namespace
{
    constexpr qint64 DotNetEpochTicks = 621355968000000000LL;

    QJsonDocument readResource(const QString &name)
    {
        QFile file(QStringLiteral(":/assets/") + name);

        if (!file.open(QIODevice::ReadOnly))
            return {};

        return LooseJson::parse(file.readAll());
    }

    QJsonObject defaults()
    {
#if defined(Q_OS_MACOS)
        const QString name = QStringLiteral("config.default.macos.json");
#elif defined(Q_OS_LINUX)
        const QString name = QStringLiteral("config.default.linux.json");
#else
        const QString name = QStringLiteral("config.default.json");
#endif

        return readResource(name).object();
    }

    /// @brief Mezcla @p over sobre @p base: los objetos se combinan y todo lo demás lo reemplaza.
    QJsonObject merge(const QJsonObject &base, const QJsonObject &over)
    {
        QJsonObject out = base;

        for (auto it = over.begin(); it != over.end(); ++it)
        {
            if (it.value().isObject() && out.value(it.key()).isObject())
                out[it.key()] = merge(out.value(it.key()).toObject(), it.value().toObject());
            else
                out[it.key()] = it.value();
        }

        return out;
    }

    QJsonObject templateById(const QString &id)
    {
        static const QJsonArray all = readResource(QStringLiteral("templates.json")).array();

        for (const QJsonValue &value : all)
            if (value.toObject().value(QStringLiteral("id")).toString() == id)
                return value.toObject();

        return {};
    }

    /// @brief Tamaño mínimo de cada tipo de widget conocido; un tipo que no está aquí no existe.
    const QHash<QString, QPair<int, int>> &widgetSizes()
    {
        static const QHash<QString, QPair<int, int>> sizes = []
        {
            QHash<QString, QPair<int, int>> result;

            for (const QJsonValue &value : readResource(QStringLiteral("widgets.json")).array())
            {
                const QJsonObject widget = value.toObject();

                result.insert(widget.value(QStringLiteral("type")).toString(), {widget.value(QStringLiteral("minW")).toInt(1), widget.value(QStringLiteral("minH")).toInt(1)});
            }

            return result;
        }();

        return sizes;
    }

    QString uniqueId(const QString &id, QSet<QString> &used)
    {
        QString unique = id;

        for (int i = 2; used.contains(unique); ++i)
            unique = QStringLiteral("%1-%2").arg(id).arg(i);

        used.insert(unique);

        return unique;
    }

    QJsonObject normalizeWidget(QJsonObject widget, bool upright, QSet<QString> &used)
    {
        const QString type = widget.value(QStringLiteral("type")).toString();
        const auto minimum = widgetSizes().value(type);

        int w = qBound(qMin(minimum.first, ConfigStore::Cols), widget.value(QStringLiteral("w")).toInt(minimum.first), ConfigStore::Cols);
        int h = qBound(qMin(minimum.second, ConfigStore::MaxRows), widget.value(QStringLiteral("h")).toInt(minimum.second), ConfigStore::MaxRows);

        widget[QStringLiteral("w")] = w;
        widget[QStringLiteral("h")] = h;
        widget[QStringLiteral("x")] = qBound(0, widget.value(QStringLiteral("x")).toInt(), ConfigStore::Cols - w);
        widget[QStringLiteral("y")] = qBound(0, widget.value(QStringLiteral("y")).toInt(), ConfigStore::MaxRows - h);

        if (widget.value(QStringLiteral("landscapeHidden")).toBool() != true)
            widget.remove(QStringLiteral("landscapeHidden"));

        if (!upright)
        {
            widget.remove(QStringLiteral("upright"));
        }
        else if (widget.value(QStringLiteral("upright")).isObject())
        {
            QJsonObject place = widget.value(QStringLiteral("upright")).toObject();

            w = qBound(qMin(minimum.first, ConfigStore::UprightCols), place.value(QStringLiteral("w")).toInt(minimum.first), ConfigStore::UprightCols);
            h = qBound(qMin(minimum.second, ConfigStore::UprightRows), place.value(QStringLiteral("h")).toInt(minimum.second), ConfigStore::UprightRows);

            place[QStringLiteral("w")] = w;
            place[QStringLiteral("h")] = h;
            place[QStringLiteral("x")] = qBound(0, place.value(QStringLiteral("x")).toInt(), ConfigStore::UprightCols - w);
            place[QStringLiteral("y")] = qBound(0, place.value(QStringLiteral("y")).toInt(), ConfigStore::UprightRows - h);
            widget[QStringLiteral("upright")] = place;
        }

        const QString base = ConfigStore::slug(widget.value(QStringLiteral("id")).toString());

        widget[QStringLiteral("id")] = uniqueId(base.isEmpty() ? type : base, used);

        return widget;
    }

    QJsonArray normalizePages(const QJsonArray &input)
    {
        QJsonArray source = input;

        if (source.isEmpty())
            for (const QString &name : ConfigStore::DefaultPages)
                source.append(QJsonObject{{"template", name}});

        QJsonArray pages;
        QSet<QString> pageIds;
        bool anyEnabled = false;

        for (const QJsonValue &value : std::as_const(source))
        {
            QJsonObject page = value.toObject();
            const QJsonObject tpl = templateById(page.value(QStringLiteral("template")).toString(page.value(QStringLiteral("type")).toString()));

            if (page.value(QStringLiteral("widgets")).toArray().isEmpty() && !tpl.isEmpty())
                page[QStringLiteral("widgets")] = tpl.value(QStringLiteral("widgets"));

            if (page.value(QStringLiteral("title")).toString().trimmed().isEmpty())
                page[QStringLiteral("title")] = tpl.value(QStringLiteral("title")).toString(QStringLiteral("Page"));

            if (page.value(QStringLiteral("icon")).toString().isEmpty())
                page[QStringLiteral("icon")] = tpl.value(QStringLiteral("icon")).toString(QStringLiteral("▫️"));

            page[QStringLiteral("title")] = page.value(QStringLiteral("title")).toString().trimmed();

            if (page.contains(QStringLiteral("idleSec")))
                page[QStringLiteral("idleSec")] = qBound(0, page.value(QStringLiteral("idleSec")).toInt(), 86400);

            QString base = ConfigStore::slug(page.value(QStringLiteral("id")).toString());

            if (base.isEmpty())
                base = ConfigStore::slug(tpl.value(QStringLiteral("id")).toString(page.value(QStringLiteral("title")).toString()));

            page[QStringLiteral("id")] = uniqueId(base.isEmpty() ? QStringLiteral("page") : base, pageIds);

            const bool upright = page.value(QStringLiteral("upright")).toBool();

            if (!upright)
                page.remove(QStringLiteral("upright"));

            page.remove(QStringLiteral("template"));
            page.remove(QStringLiteral("type"));
            page.remove(QStringLiteral("options"));

            QJsonArray widgets;
            QSet<QString> widgetIds;
            bool anyUpright = false;

            for (const QJsonValue &item : page.value(QStringLiteral("widgets")).toArray())
            {
                const QJsonObject widget = item.toObject();

                if (!widgetSizes().contains(widget.value(QStringLiteral("type")).toString()))
                    continue;

                const QJsonObject fixed = normalizeWidget(widget, upright, widgetIds);

                anyUpright = anyUpright || fixed.contains(QStringLiteral("upright"));
                widgets.append(fixed);
            }

            // Una página vertical sin ningún widget colocado en la rejilla vertical se acomoda sola.
            if (upright && !anyUpright)
                page.remove(QStringLiteral("upright"));

            page[QStringLiteral("widgets")] = widgets;

            if (!page.contains(QStringLiteral("enabled")))
                page[QStringLiteral("enabled")] = true;

            anyEnabled = anyEnabled || page.value(QStringLiteral("enabled")).toBool();
            pages.append(page);
        }

        if (!pages.isEmpty() && !anyEnabled)
        {
            QJsonObject first = pages.at(0).toObject();

            first[QStringLiteral("enabled")] = true;
            pages[0] = first;
        }

        return pages;
    }

    /// @brief Los widgets de comandos llevan guiones en sus opciones: el teléfono solo recibe lo que dibuja.
    QJsonObject publicOptions(const QJsonObject &widget)
    {
        const QJsonObject options = widget.value(QStringLiteral("options")).toObject();

        if (widget.value(QStringLiteral("type")).toString() != QLatin1String("command"))
            return options;

        QJsonObject kept;

        for (const char *key : {"title", "interval"})
            if (options.contains(QLatin1String(key)))
                kept[QLatin1String(key)] = options.value(QLatin1String(key));

        return kept;
    }

    QJsonValue emptyToNull(const QJsonValue &value) { return value.isUndefined() ? QJsonValue(QJsonValue::Null) : value; }
} // namespace

const QStringList ConfigStore::DefaultPages = {QStringLiteral("home"), QStringLiteral("ai"), QStringLiteral("work"), QStringLiteral("system"), QStringLiteral("procs"), QStringLiteral("deck")};

ConfigStore::ConfigStore(const QString &path)
    : config_(normalize({}))
    , path_(path)
{
}

QString ConfigStore::adbPath() const { return get().value(QStringLiteral("adbPath")).toString(); }

bool ConfigStore::allowKill() const
{
    for (const QJsonObject &widget : widgets(QStringLiteral("processes")))
        if (widget.value(QStringLiteral("options")).toObject().value(QStringLiteral("allowKill")).toBool(true))
            return true;

    return false;
}

QString ConfigStore::deviceSerial() const { return get().value(QStringLiteral("deviceSerial")).toString(); }

QJsonObject ConfigStore::get() const
{
    QMutexLocker locker(&lock_);

    refresh();

    return config_;
}

QStringList ConfigStore::ignoredDeviceSerials() const
{
    QStringList serials;

    for (const QJsonValue &value : get().value(QStringLiteral("ignoredDeviceSerials")).toArray())
        serials.append(value.toString());

    return serials;
}

QString ConfigStore::newToken()
{
    QByteArray bytes(32, Qt::Uninitialized);

    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(bytes.data()), bytes.size() / 4);

    return QString::fromLatin1(bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

void ConfigStore::persistGenerated()
{
    QMutexLocker locker(&lock_);

    refresh();

    QFile file(path_);
    QJsonObject onDisk;

    if (file.open(QIODevice::ReadOnly))
        onDisk = LooseJson::parse(file.readAll()).object();

    file.close();

    const QJsonObject lan = config_.value(QStringLiteral("lan")).toObject();
    const QJsonObject saved = onDisk.value(QStringLiteral("lan")).toObject();

    if (saved.value(QStringLiteral("token")) == lan.value(QStringLiteral("token")) && saved.value(QStringLiteral("webhookToken")) == lan.value(QStringLiteral("webhookToken")))
        return;

    // Se guardan los tokens sobre lo que había en el archivo, sin tocar nada más.
    QJsonObject out = onDisk;
    QJsonObject outLan = out.value(QStringLiteral("lan")).toObject();

    outLan[QStringLiteral("token")] = lan.value(QStringLiteral("token"));
    outLan[QStringLiteral("webhookToken")] = lan.value(QStringLiteral("webhookToken"));
    out[QStringLiteral("lan")] = outLan;

    if (!AppPaths::writePrivate(path_, QJsonDocument(out).toJson(QJsonDocument::Indented)))
        PHONEBOX_WARNING() << "no se pudo guardar" << path_;
    else
        stamp_ = 0;
}

QString ConfigStore::save(const QByteArray &json, const QString &expectedVersion)
{
    QJsonParseError error;
    const QJsonDocument document = LooseJson::parse(json, &error);

    if (error.error != QJsonParseError::NoError || !document.isObject())
        return QStringLiteral("Invalid JSON: ") + error.errorString();

    const QJsonObject cfg = normalize(document.object());

    for (const QJsonValue &value : cfg.value(QStringLiteral("shortcuts")).toArray())
    {
        const QJsonObject s = value.toObject();

        if (s.value(QStringLiteral("cmd")).toString().trimmed().isEmpty())
            return QStringLiteral("Shortcut '%1' has no command").arg(s.value(QStringLiteral("label")).toString());
    }

    const QJsonObject weather = cfg.value(QStringLiteral("weather")).toObject();
    const double lat = weather.value(QStringLiteral("lat")).toDouble();
    const double lon = weather.value(QStringLiteral("lon")).toDouble();

    if (lat < -90 || lat > 90 || lon < -180 || lon > 180)
        return QStringLiteral("Invalid weather location");

    static const QRegularExpression hhmm(QStringLiteral("^([01]\\d|2[0-3]):[0-5]\\d$"));
    const QJsonObject night = cfg.value(QStringLiteral("night")).toObject();

    if (!hhmm.match(night.value(QStringLiteral("start")).toString()).hasMatch() || !hhmm.match(night.value(QStringLiteral("end")).toString()).hasMatch())
        return QStringLiteral("Night mode times must be in HH:MM format");

    QMutexLocker locker(&lock_);

    if (!expectedVersion.isEmpty() && expectedVersion != version())
        return QStringLiteral("The settings were changed in another tab or window after this one loaded them. Reload the page to see them; the changes made here were not saved.");

    // Se escribe lo que llegó (con sus secciones desconocidas) y las listas ya normalizadas.
    QJsonObject out = document.object();

    for (const char *key : {"pages", "lan"})
        out[QLatin1String(key)] = cfg.value(QLatin1String(key));

    if (QFileInfo::exists(path_))
    {
        QFile::remove(path_ + QStringLiteral(".bak"));
        QFile::copy(path_, path_ + QStringLiteral(".bak"));
        AppPaths::restrictToOwner(path_ + QStringLiteral(".bak"));
    }

    if (!AppPaths::writePrivate(path_, QJsonDocument(out).toJson(QJsonDocument::Indented)))
        return QStringLiteral("Could not write the settings file");

    stamp_ = 0;

    return {};
}

QJsonObject ConfigStore::shortcut(const QString &id) const
{
    for (const QJsonValue &value : get().value(QStringLiteral("shortcuts")).toArray())
        if (value.toObject().value(QStringLiteral("id")).toString() == id)
            return value.toObject();

    return {};
}

QString ConfigStore::slug(const QString &text)
{
    static const QRegularExpression nonSlug(QStringLiteral("[^a-z0-9]+"));

    QString lower = text.toLower();

    lower.replace(QChar(0x0131), QLatin1Char('i')).replace(QChar(0x011F), QLatin1Char('g')).replace(QChar(0x00FC), QLatin1Char('u')).replace(QChar(0x015F), QLatin1Char('s')).replace(QChar(0x00F6), QLatin1Char('o')).replace(QChar(0x00E7), QLatin1Char('c'));
    lower.replace(nonSlug, QStringLiteral("-"));

    while (lower.startsWith(QLatin1Char('-')))
        lower.remove(0, 1);

    while (lower.endsWith(QLatin1Char('-')))
        lower.chop(1);

    return lower;
}

QJsonObject ConfigStore::toPublic(bool standbyForPhone) const
{
    const QJsonObject c = get();

    QJsonObject display = c.value(QStringLiteral("display")).toObject();

    // Sin un teléfono elegido por nombre, el agente no escribe el ajuste del sistema: la app no debe soltar su bloqueo de pantalla.
    if (display.value(QStringLiteral("standby")).toString(QStringLiteral("off")) != QLatin1String("off") && !standbyForPhone)
        display[QStringLiteral("standby")] = QStringLiteral("off");

    QJsonArray pages;

    for (const QJsonValue &value : c.value(QStringLiteral("pages")).toArray())
    {
        const QJsonObject page = value.toObject();
        QJsonObject out;

        for (const char *key : {"id", "title", "icon", "enabled", "idleSec", "appearance", "photoBg", "upright"})
            out[QLatin1String(key)] = emptyToNull(page.value(QLatin1String(key)));

        QJsonArray widgets;

        for (const QJsonValue &item : page.value(QStringLiteral("widgets")).toArray())
        {
            const QJsonObject widget = item.toObject();
            QJsonObject w;

            for (const char *key : {"id", "type", "x", "y", "w", "h", "appearance", "upright", "landscapeHidden"})
                w[QLatin1String(key)] = emptyToNull(widget.value(QLatin1String(key)));

            w[QStringLiteral("options")] = publicOptions(widget);
            widgets.append(w);
        }

        out[QStringLiteral("widgets")] = widgets;
        out[QStringLiteral("pictureRev")] = QJsonValue(QJsonValue::Null);
        pages.append(out);
    }

    QJsonArray shortcuts;

    for (const QJsonValue &value : c.value(QStringLiteral("shortcuts")).toArray())
    {
        const QJsonObject s = value.toObject();
        const QString cmd = s.value(QStringLiteral("cmd")).toString();

        shortcuts.append(QJsonObject{
            {"id", s.value(QStringLiteral("id"))},
            {"label", s.value(QStringLiteral("label"))},
            {"icon", s.value(QStringLiteral("icon"))},
            {"color", s.value(QStringLiteral("color"))},
            {"iconSize", s.value(QStringLiteral("iconSize"))},
            {"toggle", s.value(QStringLiteral("toggle")).toBool() || cmd == QLatin1String("builtin:mute")},
            {"hold", s.contains(QStringLiteral("longPress")) && !s.value(QStringLiteral("longPress")).isNull()},
            {"cycle", cmd == QLatin1String("builtin:cycle") && !s.value(QStringLiteral("cycle")).toArray().isEmpty()},
            {"iconRev", QJsonValue(QJsonValue::Null)},
            {"iconUpload", false},
        });
    }

    QJsonArray rules;

    for (const QJsonValue &value : c.value(QStringLiteral("rules")).toArray())
    {
        const QJsonObject r = value.toObject();

        rules.append(QJsonObject{{"id", r.value(QStringLiteral("id"))}, {"name", r.value(QStringLiteral("name"))}, {"enabled", r.value(QStringLiteral("enabled"))}, {"when", r.value(QStringLiteral("when"))}, {"then", r.value(QStringLiteral("then"))}});
    }

    const QJsonObject charge = c.value(QStringLiteral("charge")).toObject();
    const QJsonObject workBuddy = c.value(QStringLiteral("workBuddy")).toObject();
    const QJsonObject bridge = c.value(QStringLiteral("bridge")).toObject();

    return QJsonObject{
        {"weather", c.value(QStringLiteral("weather"))},
        {"codexBar", c.value(QStringLiteral("codexBar"))},
        {"night", c.value(QStringLiteral("night"))},
        {"display", display},
        {"homePage", QJsonValue(QJsonValue::Null)},
        {"wallpaperRev", QJsonValue(QJsonValue::Null)},
        {"customFont", QJsonValue(QJsonValue::Null)},
        {"soundRevs", QJsonValue(QJsonValue::Null)},
        {"pages", pages},
        {"cameras", QJsonArray()},
        {"shortcuts", shortcuts},
        {"rules", rules},
        {"charge", QJsonObject{{"enabled", charge.value(QStringLiteral("enabled"))}, {"min", charge.value(QStringLiteral("min"))}, {"max", charge.value(QStringLiteral("max"))}, {"reminders", charge.value(QStringLiteral("reminders"))}, {"reminderAutoDismiss", charge.value(QStringLiteral("reminderAutoDismiss"))}}},
        {"opencode", QJsonObject{{"alwaysCountdownSec", c.value(QStringLiteral("opencode")).toObject().value(QStringLiteral("alwaysCountdownSec"))}}},
        {"workBuddy", QJsonObject{{"phoneApprovals", workBuddy.value(QStringLiteral("phoneApprovals")).toBool()}, {"sessions", workBuddy.value(QStringLiteral("sessions")).toBool()}, {"onlyWhenAway", workBuddy.value(QStringLiteral("onlyWhenAway")).toBool()}, {"showProgress", workBuddy.value(QStringLiteral("showProgress")).toBool()}, {"shareSessionTitles", workBuddy.value(QStringLiteral("shareSessionTitles")).toBool()}, {"alwaysCountdownSec", workBuddy.value(QStringLiteral("alwaysCountdownSec"))}, {"progressDetail", workBuddy.value(QStringLiteral("progressDetail")).toString(QStringLiteral("off")).toLower()}}},
        {"bridge", QJsonObject{{"clipboard", bridge.value(QStringLiteral("clipboard")).toBool()}, {"notifications", bridge.value(QStringLiteral("notifications")).toBool()}, {"copyCodes", bridge.value(QStringLiteral("copyCodes")).toBool()}, {"supported", AppPaths::os() == QLatin1String("macos") || AppPaths::os() == QLatin1String("linux")}}},
        {"homeAssistant", QJsonValue(QJsonValue::Null)},
        {"mqttActions", QJsonValue(QJsonValue::Null)},
    };
}

bool ConfigStore::usesUsbDevice(const QString &serial) const
{
    const QString chosen = deviceSerial();
    const bool network = serial.contains(QLatin1Char(':')) || serial.endsWith(QStringLiteral("._tcp"), Qt::CaseInsensitive);

    return (chosen.isEmpty() ? !network : chosen == serial) && !ignoredDeviceSerials().contains(serial);
}

QString ConfigStore::version() const
{
    QMutexLocker locker(&lock_);

    const QFileInfo info(path_);

    if (!info.exists())
        return QStringLiteral("0");

    return QString::number(info.lastModified().toMSecsSinceEpoch() * 10000LL + DotNetEpochTicks);
}

bool ConfigStore::versionConflict(const QString &header) const
{
    bool ok = false;

    header.toLongLong(&ok);

    return ok && header != version();
}

QList<QJsonObject> ConfigStore::widgets(const QString &type) const
{
    QList<QJsonObject> out;

    for (const QJsonValue &pageValue : get().value(QStringLiteral("pages")).toArray())
    {
        const QJsonObject page = pageValue.toObject();

        if (!page.value(QStringLiteral("enabled")).toBool(true))
            continue;

        for (const QJsonValue &widgetValue : page.value(QStringLiteral("widgets")).toArray())
            if (widgetValue.toObject().value(QStringLiteral("type")).toString() == type)
                out.append(widgetValue.toObject());
    }

    return out;
}

bool ConfigStore::writeDefaultFile() const
{
    if (QFileInfo::exists(path_))
        return false;

#if defined(Q_OS_MACOS)
    QFile source(QStringLiteral(":/assets/config.default.macos.json"));
#elif defined(Q_OS_LINUX)
    QFile source(QStringLiteral(":/assets/config.default.linux.json"));
#else
    QFile source(QStringLiteral(":/assets/config.default.json"));
#endif

    if (!source.open(QIODevice::ReadOnly))
        return false;

    return AppPaths::writePrivate(path_, source.readAll());
}

QJsonObject ConfigStore::normalize(const QJsonObject &input)
{
    QJsonObject merged = merge(defaults(), input);

    // Las listas del usuario no se mezclan con las de fábrica: son solo del archivo.
    for (const char *key : {"pages", "shortcuts", "rules"})
        merged[QLatin1String(key)] = input.value(QLatin1String(key)).toArray();

    merged[QStringLiteral("pages")] = normalizePages(merged.value(QStringLiteral("pages")).toArray());

    const int port = merged.value(QStringLiteral("libreHardwareMonitorPort")).toInt(8085);

    merged[QStringLiteral("libreHardwareMonitorPort")] = (port < 1 || port > 65535) ? 8085 : port;

    QJsonObject lan = merged.value(QStringLiteral("lan")).toObject();

    lan[QStringLiteral("discoverable")] = lan.value(QStringLiteral("discoverable")).toBool(false);
    lan[QStringLiteral("enabled")] = lan.value(QStringLiteral("enabled")).toBool(false);
    lan[QStringLiteral("port")] = qBound(1024, lan.value(QStringLiteral("port")).toInt(8766), 65535);

    if (lan.value(QStringLiteral("token")).toString().trimmed().isEmpty())
        lan[QStringLiteral("token")] = newToken();

    if (lan.value(QStringLiteral("webhookToken")).toString().trimmed().isEmpty())
        lan[QStringLiteral("webhookToken")] = newToken();

    merged[QStringLiteral("lan")] = lan;

    return merged;
}

void ConfigStore::refresh() const
{
    const QFileInfo info(path_);
    const qint64 stamp = info.exists() ? info.lastModified().toMSecsSinceEpoch() : 0;

    if (stamp == stamp_ && stamp != 0)
        return;

    // Sin archivo se siguen usando los ajustes por defecto (y los tokens ya generados).
    if (!info.exists())
        return;

    QFile file(path_);

    if (!file.open(QIODevice::ReadOnly))
        return;

    QJsonParseError error;
    const QJsonDocument document = LooseJson::parse(file.readAll(), &error);

    if (error.error != QJsonParseError::NoError || !document.isObject())
    {
        PHONEBOX_WARNING() << "no se pudo leer" << path_ << ":" << error.errorString();
        stamp_ = stamp;

        return;
    }

    config_ = normalize(document.object());
    stamp_ = stamp;
}
