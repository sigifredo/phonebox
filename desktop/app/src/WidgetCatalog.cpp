

// own
#include <LooseJson.hpp>
#include <WidgetCatalog.hpp>

// qt
#include <QFile>
#include <QJsonDocument>

namespace
{
    QJsonArray readArray(const QString &name)
    {
        QFile file(QStringLiteral(":/assets/") + name);

        if (!file.open(QIODevice::ReadOnly))
            return {};

        return LooseJson::parse(file.readAll()).array();
    }

    WidgetCatalog::Option option(const QJsonObject &json)
    {
        WidgetCatalog::Option out;

        out.key = json.value(QStringLiteral("key")).toString();
        out.label = json.value(QStringLiteral("label")).toString();
        out.type = json.value(QStringLiteral("type")).toString();
        out.defaultValue = json.value(QStringLiteral("default"));
        out.section = json.value(QStringLiteral("section")).toString();
        out.labelWhen = json.value(QStringLiteral("labelWhen")).toObject();
        out.showWhen = json.value(QStringLiteral("showWhen")).toObject();
        out.hasMin = json.contains(QStringLiteral("min"));
        out.hasMax = json.contains(QStringLiteral("max"));
        out.min = json.value(QStringLiteral("min")).toDouble();
        out.max = json.value(QStringLiteral("max")).toDouble();

        // `step: "any"` es un número libre.
        if (json.value(QStringLiteral("step")).isString())
            out.anyStep = true;
        else if (json.contains(QStringLiteral("step")))
            out.step = json.value(QStringLiteral("step")).toDouble(1);

        for (const QJsonValue &choice : json.value(QStringLiteral("choices")).toArray())
            out.choices.append({choice.toArray().at(0).toString(), choice.toArray().at(1).toString()});

        return out;
    }

    QList<WidgetCatalog::Info> build()
    {
        QList<WidgetCatalog::Info> list;

        for (const QJsonValue &value : readArray(QStringLiteral("widgets.json")))
        {
            const QJsonObject json = value.toObject();
            WidgetCatalog::Info info;

            info.type = json.value(QStringLiteral("type")).toString();
            info.category = json.value(QStringLiteral("category")).toString();
            info.name = json.value(QStringLiteral("name")).toString();
            info.icon = json.value(QStringLiteral("icon")).toString();
            info.desc = json.value(QStringLiteral("desc")).toString();
            info.w = json.value(QStringLiteral("w")).toInt(1);
            info.h = json.value(QStringLiteral("h")).toInt(1);
            info.minW = json.value(QStringLiteral("minW")).toInt(1);
            info.minH = json.value(QStringLiteral("minH")).toInt(1);

            for (const QJsonValue &opt : json.value(QStringLiteral("options")).toArray())
                info.options.append(option(opt.toObject()));

            list.append(info);
        }

        return list;
    }
} // namespace

const QList<WidgetCatalog::Info> &WidgetCatalog::all()
{
    static const QList<Info> list = build();

    return list;
}

QStringList WidgetCatalog::categories()
{
    QStringList out;

    for (const Info &info : all())
        if (!out.contains(info.category))
            out.append(info.category);

    return out;
}

QJsonObject WidgetCatalog::defaultOptions(const QString &type)
{
    QJsonObject out;
    const Info *info = find(type);

    if (!info)
        return out;

    for (const Option &opt : info->options)
        out[opt.key] = opt.defaultValue;

    return out;
}

const WidgetCatalog::Info *WidgetCatalog::find(const QString &type)
{
    for (const Info &info : all())
        if (info.type == type)
            return &info;

    return nullptr;
}

bool WidgetCatalog::shown(const Option &option, const QJsonObject &values)
{
    if (option.showWhen.isEmpty())
        return true;

    const QString key = option.showWhen.value(QStringLiteral("key")).toString();
    const QJsonValue current = values.contains(key) ? values.value(key) : QJsonValue();

    if (option.showWhen.contains(QStringLiteral("is")))
        return current == option.showWhen.value(QStringLiteral("is"));

    if (option.showWhen.contains(QStringLiteral("not")))
        return current != option.showWhen.value(QStringLiteral("not"));

    return true;
}

QJsonArray WidgetCatalog::templates() { return readArray(QStringLiteral("templates.json")); }
