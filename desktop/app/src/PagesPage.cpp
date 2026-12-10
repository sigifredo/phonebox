

// own
#include <ConfigStore.hpp>
#include <PagesPage.hpp>
#include <ShortcutsPage.hpp>
#include <Texts.hpp>
#include <WidgetCatalog.hpp>

// qt
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QMenu>
#include <QScrollArea>
#include <QVBoxLayout>

namespace
{
    QStringList ids(const QList<QJsonObject> &pages)
    {
        QStringList out;

        for (const QJsonObject &page : pages)
            out.append(page.value(QStringLiteral("id")).toString());

        return out;
    }

    QString listText(const QJsonObject &page)
    {
        const QString text = QStringLiteral("%1 %2").arg(page.value(QStringLiteral("icon")).toString(), page.value(QStringLiteral("title")).toString()).trimmed();

        return page.value(QStringLiteral("enabled")).toBool(true) ? text : text + QStringLiteral(" ⏸");
    }
} // namespace

PagesPage::PagesPage(QWidget *parent)
    : SettingsPage(parent)
    , addWidget_(new QPushButton(Texts::txt("Añadir widget", "Add widget", "Ajouter un widget")))
    , canvas_(new PageCanvas)
    , enabled_(new QCheckBox(Texts::txt("Se muestra en el teléfono", "Shown on the phone", "Affichée sur le téléphone")))
    , icon_(new QLineEdit)
    , idle_(new QSpinBox)
    , kinds_(new QComboBox)
    , list_(new QListWidget)
    , message_(new QLabel)
    , options_(new OptionsForm)
    , removeWidget_(new QPushButton(Texts::txt("Quitar widget", "Remove widget", "Retirer le widget")))
    , titleEdit_(new QLineEdit)
    , upright_(new QCheckBox(Texts::txt("Página vertical (6 columnas)", "Portrait page (6 columns)", "Page verticale (6 colonnes)")))
{
    idle_->setRange(0, 86400);
    idle_->setSuffix(QStringLiteral(" s"));
    idle_->setSpecialValueText(Texts::txt("Nunca", "Never", "Jamais"));
    kinds_->setMaxVisibleItems(25);
    message_->setWordWrap(true);

    // Los widgets por categoría, con su nombre.
    for (const QString &category : WidgetCatalog::categories())
    {
        for (const WidgetCatalog::Info &info : WidgetCatalog::all())
            if (info.category == category)
                kinds_->addItem(QStringLiteral("%1 · %2 %3").arg(category, info.icon, info.name), info.type);
    }

    auto *add = new QPushButton(QStringLiteral("+"));
    auto *copy = new QPushButton(Texts::txt("Copiar", "Copy", "Copier"));
    auto *remove = new QPushButton(QStringLiteral("−"));
    auto *up = new QPushButton(QStringLiteral("↑"));
    auto *down = new QPushButton(QStringLiteral("↓"));
    auto *menu = new QMenu(add);
    auto *blank = menu->addAction(Texts::txt("Página en blanco", "Blank page", "Page vide"));

    menu->addSeparator();

    const QJsonArray templates = WidgetCatalog::templates();

    for (int i = 0; i < templates.size(); ++i)
    {
        const QJsonObject tpl = templates[i].toObject();
        QAction *action = menu->addAction(QStringLiteral("%1 %2").arg(tpl.value(QStringLiteral("icon")).toString(), tpl.value(QStringLiteral("title")).toString()));

        action->setToolTip(tpl.value(QStringLiteral("desc")).toString());
        connect(action, &QAction::triggered, this, [this, i] { addTemplate(i); });
    }

    add->setMenu(menu);
    connect(blank, &QAction::triggered, this, &PagesPage::addBlank);

    auto *buttons = new QHBoxLayout;

    for (QPushButton *button : {add, copy, remove, up, down})
        buttons->addWidget(button);

    auto *left = new QVBoxLayout;

    list_->setFixedWidth(210);
    left->addWidget(list_, 1);
    left->addLayout(buttons);

    auto *props = new QFormLayout;
    auto *titleRow = new QHBoxLayout;

    titleRow->addWidget(icon_);
    titleRow->addWidget(titleEdit_, 1);
    icon_->setFixedWidth(60);
    props->addRow(Texts::txt("Icono y título", "Icon and title", "Icône et titre"), titleRow);
    props->addRow(enabled_);
    props->addRow(upright_);
    props->addRow(Texts::txt("Volver aquí tras", "Return here after", "Revenir ici après"), idle_);

    auto *pick = new QHBoxLayout;

    pick->addWidget(kinds_, 1);
    pick->addWidget(addWidget_);
    pick->addWidget(removeWidget_);

    auto *optionsScroll = new QScrollArea;
    auto *optionsBox = new QGroupBox(Texts::txt("Opciones del widget", "Widget options", "Options du widget"));
    auto *optionsLayout = new QVBoxLayout(optionsBox);

    optionsLayout->addWidget(options_);
    optionsLayout->addStretch();
    optionsScroll->setWidget(optionsBox);
    optionsScroll->setWidgetResizable(true);
    optionsScroll->setMinimumWidth(280);

    auto *canvasScroll = new QVBoxLayout;

    canvasScroll->addLayout(props);
    canvasScroll->addLayout(pick);
    canvasScroll->addWidget(message_);
    canvasScroll->addWidget(canvas_, 1);

    auto *layout = new QHBoxLayout(this);

    layout->addLayout(left);
    layout->addLayout(canvasScroll, 2);
    layout->addWidget(optionsScroll, 1);

    connect(list_, &QListWidget::currentRowChanged, this, &PagesPage::select);
    connect(copy, &QPushButton::clicked, this, &PagesPage::duplicate);
    connect(remove, &QPushButton::clicked, this, &PagesPage::remove);
    connect(up, &QPushButton::clicked, this, [this] { move(-1); });
    connect(down, &QPushButton::clicked, this, [this] { move(1); });

    for (QLineEdit *edit : {icon_, titleEdit_})
        connect(edit, &QLineEdit::textEdited, this, &PagesPage::edited);

    for (QCheckBox *box : {enabled_, upright_})
        connect(box, &QCheckBox::clicked, this, &PagesPage::edited);

    connect(idle_, &QSpinBox::valueChanged, this, &PagesPage::edited);
    connect(addWidget_, &QPushButton::clicked, this, [this]
            {
                if (!current())
                    return;

                if (canvas_->addWidget(kinds_->currentData().toString()))
                    message_->clear();
                else
                    message_->setText(Texts::txt("No cabe: la página está llena.", "No room: the page is full.", "Pas de place : la page est pleine."));
            });
    connect(removeWidget_, &QPushButton::clicked, canvas_, &PageCanvas::removeSelected);
    connect(canvas_, &PageCanvas::modified, this, [this]
            {
                syncWidgets();
                emit changed();
            });
    connect(canvas_, &PageCanvas::selectionChanged, this, &PagesPage::showOptions);
    connect(options_, &OptionsForm::edited, this, [this]
            {
                canvas_->setOptions(canvas_->selected(), options_->options());
                syncWidgets();
                emit changed();
            });
}

void PagesPage::load(const QJsonObject &config)
{
    pages_.clear();

    for (const QJsonValue &value : config.value(QStringLiteral("pages")).toArray())
        pages_.append(value.toObject());

    shortcutEntries_.clear();

    for (const QJsonValue &value : config.value(QStringLiteral("shortcuts")).toArray())
        shortcutEntries_.append({value.toObject().value(QStringLiteral("id")).toString(), value.toObject().value(QStringLiteral("label")).toString()});

    refreshList(list_->currentRow() >= 0 ? qMin(list_->currentRow(), static_cast<int>(pages_.size()) - 1) : 0);
}

void PagesPage::store(QJsonObject &config) const
{
    QJsonArray array;

    for (const QJsonObject &page : pages_)
        array.append(page);

    config[QStringLiteral("pages")] = array;
}

QString PagesPage::title() const { return Texts::txt("Páginas", "Pages", "Pages"); }

QJsonObject *PagesPage::current()
{
    const int row = list_->currentRow();

    return row >= 0 && row < pages_.size() ? &pages_[row] : nullptr;
}

void PagesPage::refreshList(int selectRow)
{
    const QSignalBlocker blocker(list_);

    list_->clear();

    for (const QJsonObject &page : pages_)
        list_->addItem(listText(page));

    pageEntries_.clear();

    for (const QJsonObject &page : pages_)
        pageEntries_.append({page.value(QStringLiteral("id")).toString(), page.value(QStringLiteral("title")).toString()});

    if (!pages_.isEmpty())
        list_->setCurrentRow(qBound(0, selectRow, static_cast<int>(pages_.size()) - 1));

    syncForm();
}

void PagesPage::showOptions(int widget)
{
    const QJsonArray widgets = canvas_->widgets();

    if (widget < 0 || widget >= widgets.size())
    {
        options_->setWidget(QString(), {}, {}, {});
        removeWidget_->setEnabled(false);

        return;
    }

    const QJsonObject item = widgets[widget].toObject();

    removeWidget_->setEnabled(true);
    options_->setWidget(item.value(QStringLiteral("type")).toString(), item.value(QStringLiteral("options")).toObject(), shortcutEntries_, pageEntries_);
}

void PagesPage::syncForm()
{
    const QJsonObject *page = current();
    const QSignalBlocker blockers[] = {QSignalBlocker(icon_), QSignalBlocker(titleEdit_), QSignalBlocker(enabled_), QSignalBlocker(upright_), QSignalBlocker(idle_)};

    loading_ = true;

    for (QWidget *widget : std::initializer_list<QWidget *>{addWidget_, canvas_, enabled_, icon_, idle_, kinds_, titleEdit_, upright_})
        widget->setEnabled(page != nullptr);

    if (!page)
    {
        canvas_->setWidgets({}, false);
        loading_ = false;

        return;
    }

    titleEdit_->setText(page->value(QStringLiteral("title")).toString());
    icon_->setText(page->value(QStringLiteral("icon")).toString());
    enabled_->setChecked(page->value(QStringLiteral("enabled")).toBool(true));
    upright_->setChecked(page->value(QStringLiteral("upright")).toBool());
    idle_->setValue(page->value(QStringLiteral("idleSec")).toInt());
    message_->clear();
    canvas_->setWidgets(page->value(QStringLiteral("widgets")).toArray(), upright_->isChecked());
    loading_ = false;
}

void PagesPage::syncWidgets()
{
    QJsonObject *page = current();

    if (page)
        (*page)[QStringLiteral("widgets")] = canvas_->widgets();
}

void PagesPage::addBlank()
{
    const QString title = Texts::txt("Página nueva", "New page", "Nouvelle page");

    pages_.append(QJsonObject{{"id", ShortcutsPage::uniqueId(title, ids(pages_))}, {"title", title}, {"icon", QStringLiteral("▫️")}, {"widgets", QJsonArray()}});
    refreshList(static_cast<int>(pages_.size()) - 1);
    emit changed();
}

void PagesPage::addTemplate(int index)
{
    const QJsonObject tpl = WidgetCatalog::templates().at(index).toObject();
    QJsonObject page{{"id", ShortcutsPage::uniqueId(tpl.value(QStringLiteral("id")).toString(), ids(pages_))}, {"title", tpl.value(QStringLiteral("title")).toString()}, {"icon", tpl.value(QStringLiteral("icon")).toString()}, {"widgets", tpl.value(QStringLiteral("widgets")).toArray()}};

    // Cada widget de la plantilla recibe un id propio y todas las opciones.
    QJsonArray widgets;
    QStringList taken;

    for (const QJsonValue &value : page.value(QStringLiteral("widgets")).toArray())
    {
        QJsonObject widget = value.toObject();
        const QString type = widget.value(QStringLiteral("type")).toString();
        QJsonObject options = WidgetCatalog::defaultOptions(type);
        const QJsonObject given = widget.value(QStringLiteral("options")).toObject();

        for (auto it = given.begin(); it != given.end(); ++it)
            options[it.key()] = it.value();

        QString id = type;

        for (int n = 2; taken.contains(id); ++n)
            id = QStringLiteral("%1-%2").arg(type).arg(n);

        taken.append(id);
        widget[QStringLiteral("id")] = id;
        widget[QStringLiteral("options")] = options;
        widgets.append(widget);
    }

    page[QStringLiteral("widgets")] = widgets;
    pages_.append(page);
    refreshList(static_cast<int>(pages_.size()) - 1);
    emit changed();
}

void PagesPage::duplicate()
{
    const QJsonObject *source = current();

    if (!source)
        return;

    QJsonObject copy = *source;
    const QString title = source->value(QStringLiteral("title")).toString() + QStringLiteral(" 2");

    copy[QStringLiteral("id")] = ShortcutsPage::uniqueId(title, ids(pages_));
    copy[QStringLiteral("title")] = title;
    pages_.insert(list_->currentRow() + 1, copy);
    refreshList(list_->currentRow() + 1);
    emit changed();
}

void PagesPage::edited()
{
    QJsonObject *page = current();

    if (!page || loading_)
        return;

    (*page)[QStringLiteral("title")] = titleEdit_->text();
    (*page)[QStringLiteral("icon")] = icon_->text();

    if (enabled_->isChecked())
        page->remove(QStringLiteral("enabled"));
    else
        (*page)[QStringLiteral("enabled")] = false;

    if (idle_->value() > 0)
        (*page)[QStringLiteral("idleSec")] = idle_->value();
    else
        page->remove(QStringLiteral("idleSec"));

    const bool wasUpright = page->value(QStringLiteral("upright")).toBool();

    if (upright_->isChecked())
        (*page)[QStringLiteral("upright")] = true;
    else
        page->remove(QStringLiteral("upright"));

    list_->currentItem()->setText(listText(*page));

    // Cambiar de orientación cambia la rejilla; el lienzo se arma de nuevo.
    if (wasUpright != upright_->isChecked())
        canvas_->setWidgets(page->value(QStringLiteral("widgets")).toArray(), upright_->isChecked());

    emit changed();
}

void PagesPage::move(int step)
{
    const int row = list_->currentRow();
    const int target = row + step;

    if (row < 0 || target < 0 || target >= pages_.size())
        return;

    pages_.swapItemsAt(row, target);
    refreshList(target);
    emit changed();
}

void PagesPage::remove()
{
    const int row = list_->currentRow();

    if (row < 0)
        return;

    pages_.removeAt(row);
    refreshList(row);
    emit changed();
}

void PagesPage::select(int) { syncForm(); }
