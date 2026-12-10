

// own
#include <OptionsForm.hpp>

// qt
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace
{
    QJsonValue parseJson(const QString &text, const QJsonValue &fallback)
    {
        QJsonParseError error;
        const QJsonDocument document = QJsonDocument::fromJson(QByteArrayLiteral("[") + text.toUtf8() + QByteArrayLiteral("]"), &error);

        if (error.error != QJsonParseError::NoError || document.array().size() != 1)
            return fallback;

        return document.array().first();
    }

    QString jsonText(const QJsonValue &value)
    {
        if (value.isString())
            return value.toString();

        if (value.isArray())
            return QString::fromUtf8(QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact));

        if (value.isObject())
            return QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));

        if (value.isBool())
            return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");

        if (value.isDouble())
            return QString::number(value.toDouble(), 'g', 15);

        return {};
    }

    QStringList stringList(const QJsonValue &value)
    {
        QStringList out;

        for (const QJsonValue &item : value.toArray())
            out.append(item.toString());

        return out;
    }

    /// @brief Una lista de casillas, una por elección, que guarda la lista de las marcadas.
    QWidget *checks(const QList<QPair<QString, QString>> &choices, const QStringList &selected, const std::function<void(const QJsonArray &)> &changed)
    {
        auto *box = new QWidget;
        auto *layout = new QVBoxLayout(box);

        layout->setContentsMargins(0, 0, 0, 0);

        for (const auto &choice : choices)
        {
            auto *check = new QCheckBox(choice.second.isEmpty() ? choice.first : choice.second);

            check->setProperty("id", choice.first);
            check->setChecked(selected.contains(choice.first));
            layout->addWidget(check);

            QObject::connect(check, &QCheckBox::toggled, box, [box, changed]
                             {
                                 QJsonArray ids;

                                 for (const QCheckBox *other : box->findChildren<QCheckBox *>())
                                     if (other->isChecked())
                                         ids.append(other->property("id").toString());

                                 changed(ids);
                             });
        }

        return box;
    }
} // namespace

OptionsForm::OptionsForm(QWidget *parent)
    : QWidget(parent)
    , form_(new QFormLayout(this))
{
    form_->setContentsMargins(0, 0, 0, 0);
}

QJsonObject OptionsForm::options() const { return values_; }

void OptionsForm::setWidget(const QString &type, const QJsonObject &options, const QList<Entry> &shortcuts, const QList<Entry> &pages)
{
    clear();
    values_ = options;

    const WidgetCatalog::Info *info = WidgetCatalog::find(type);

    if (!info)
        return;

    QString section;

    for (const WidgetCatalog::Option &option : info->options)
    {
        if (!values_.contains(option.key))
            values_[option.key] = option.defaultValue;

        if (!option.section.isEmpty() && option.section != section)
        {
            auto *header = new QLabel(QStringLiteral("<b>%1</b>").arg(option.section));

            form_->addRow(header);
            section = option.section;
        }

        Row row;

        row.option = option;
        row.editor = editor(option, values_.value(option.key), shortcuts, pages);
        row.label = new QLabel(option.label);
        static_cast<QLabel *>(row.label)->setWordWrap(true);
        form_->addRow(row.label, row.editor);
        rows_.append(row);
    }

    updateRows();
}

void OptionsForm::clear()
{
    rows_.clear();

    while (form_->rowCount() > 0)
        form_->removeRow(0);
}

QWidget *OptionsForm::editor(const WidgetCatalog::Option &option, const QJsonValue &value, const QList<Entry> &shortcuts, const QList<Entry> &pages)
{
    const QString key = option.key;
    const QString type = option.type;

    if (type == QLatin1String("bool"))
    {
        auto *box = new QCheckBox;

        box->setChecked(value.toBool());
        connect(box, &QCheckBox::toggled, this, [this, key](bool on) { set(key, on); });

        return box;
    }

    if (type == QLatin1String("number"))
    {
        auto *box = new QDoubleSpinBox;
        const bool whole = !option.anyStep && option.step >= 1 && option.defaultValue.toDouble() == std::floor(option.defaultValue.toDouble()) && option.step == std::floor(option.step);

        box->setDecimals(whole ? 0 : 4);
        box->setRange(option.hasMin ? option.min : -1e12, option.hasMax ? option.max : 1e12);
        box->setSingleStep(option.anyStep ? 1 : option.step);
        box->setValue(value.toDouble());
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, key](double number) { set(key, number); });

        return box;
    }

    if (type == QLatin1String("select"))
    {
        auto *box = new QComboBox;

        for (const auto &choice : option.choices)
            box->addItem(choice.second, choice.first);

        // Un valor que ya no es una elección (de otra versión) se conserva a la vista.
        if (box->findData(value.toString()) < 0)
            box->addItem(value.toString(), value.toString());

        box->setCurrentIndex(box->findData(value.toString()));
        connect(box, &QComboBox::activated, this, [this, key, box] { set(key, box->currentData().toString()); });

        return box;
    }

    if (type == QLatin1String("multi"))
        return checks(option.choices, stringList(value), [this, key](const QJsonArray &ids) { set(key, ids); });

    if (type == QLatin1String("shortcuts"))
        return checks(shortcuts, stringList(value), [this, key](const QJsonArray &ids) { set(key, ids); });

    if (type == QLatin1String("pages"))
        return checks(pages, stringList(value), [this, key](const QJsonArray &ids) { set(key, ids); });

    if (type == QLatin1String("shortcut"))
    {
        auto *box = new QComboBox;

        box->addItem(QString(), QString());

        for (const Entry &entry : shortcuts)
            box->addItem(entry.second, entry.first);

        if (box->findData(value.toString()) < 0)
            box->addItem(value.toString(), value.toString());

        box->setCurrentIndex(box->findData(value.toString()));
        connect(box, &QComboBox::activated, this, [this, key, box] { set(key, box->currentData().toString()); });

        return box;
    }

    if (type == QLatin1String("lines"))
    {
        auto *edit = new QPlainTextEdit(stringList(value).join(QLatin1Char('\n')));

        edit->setMaximumHeight(100);
        connect(edit, &QPlainTextEdit::textChanged, this, [this, key, edit]
                {
                    QJsonArray lines;

                    for (const QString &line : edit->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                        if (!line.trimmed().isEmpty())
                            lines.append(line.trimmed());

                    set(key, lines);
                });

        return edit;
    }

    if (type == QLatin1String("textarea"))
    {
        auto *edit = new QPlainTextEdit(value.toString());

        edit->setMaximumHeight(100);
        connect(edit, &QPlainTextEdit::textChanged, this, [this, key, edit] { set(key, edit->toPlainText()); });

        return edit;
    }

    if (type == QLatin1String("color"))
    {
        auto *button = new QPushButton(value.toString());

        button->setStyleSheet(QStringLiteral("background-color: %1;").arg(QColor(value.toString()).isValid() ? value.toString() : QStringLiteral("transparent")));
        connect(button, &QPushButton::clicked, this, [this, key, button]
                {
                    const QColor chosen = QColorDialog::getColor(QColor(button->text()), this);

                    if (!chosen.isValid())
                        return;

                    button->setText(chosen.name());
                    button->setStyleSheet(QStringLiteral("background-color: %1;").arg(chosen.name()));
                    set(key, chosen.name());
                });

        return button;
    }

    // Texto y control-target son cadenas. El resto de los tipos (dispositivos, juegos, Home Assistant...) llegan con sus integraciones: mientras
    // tanto se editan como JSON, sin perder lo que ya tienen.
    auto *edit = new QLineEdit(jsonText(value));
    const bool plain = type == QLatin1String("text") || type == QLatin1String("control-target");

    if (!plain)
        edit->setToolTip(QStringLiteral("JSON"));

    connect(edit, &QLineEdit::textEdited, this, [this, key, plain, value](const QString &text) { set(key, plain ? QJsonValue(text) : parseJson(text, value)); });

    return edit;
}

void OptionsForm::set(const QString &key, const QJsonValue &value)
{
    values_[key] = value;
    updateRows();
    emit edited();
}

void OptionsForm::updateRows()
{
    for (const Row &row : rows_)
    {
        const bool visible = WidgetCatalog::shown(row.option, values_);

        row.label->setVisible(visible);
        row.editor->setVisible(visible);

        // labelWhen: otra etiqueta mientras otra opción vale algo.
        QString text = row.option.label;
        const QJsonObject when = row.option.labelWhen;

        if (!when.isEmpty() && values_.value(when.value(QStringLiteral("key")).toString()) == when.value(QStringLiteral("is")))
            text = when.value(QStringLiteral("label")).toString(text);

        static_cast<QLabel *>(row.label)->setText(text);
    }
}
