

// own
#include <ConfigStore.hpp>
#include <Shortcuts.hpp>
#include <ShortcutsPage.hpp>
#include <ShortcutValues.hpp>
#include <Texts.hpp>

// qt
#include <QColorDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QVBoxLayout>

namespace
{
    constexpr const char *Program = "";

    struct Kind
    {
        const char *cmd;
        const char *es;
        const char *en;
        const char *fr;
    };

    const Kind Kinds[] = {
        {Program, "Programa, dirección o archivo", "Program, address or file", "Programme, adresse ou fichier"},
        {"builtin:keys", "Combinación de teclas", "Key combination", "Combinaison de touches"},
        {"builtin:text", "Escribir un texto", "Type some text", "Saisir un texte"},
        {"builtin:macro", "Macro (varios pasos)", "Macro (several steps)", "Macro (plusieurs étapes)"},
        {"builtin:wake", "Despertar otro equipo (Wake-on-LAN)", "Wake another computer (Wake-on-LAN)", "Réveiller un autre ordinateur (Wake-on-LAN)"},
        {"builtin:lock", "Bloquear el equipo", "Lock the computer", "Verrouiller l'ordinateur"},
        {"builtin:monitor-off", "Apagar la pantalla", "Turn the screen off", "Éteindre l'écran"},
        {"builtin:mute", "Silenciar el sonido", "Mute the sound", "Couper le son"},
    };

    /// @brief Escribe @p value en @p key, o quita la clave si está vacío: el archivo no se llena de textos vacíos.
    void put(QJsonObject &object, const char *key, const QString &value)
    {
        if (value.trimmed().isEmpty())
            object.remove(QLatin1String(key));
        else
            object[QLatin1String(key)] = value;
    }

    QString colorStyle(const QString &color) { return QStringLiteral("background-color: %1;").arg(QColor(color).isValid() ? color : QStringLiteral("transparent")); }
} // namespace

ShortcutsPage::ShortcutsPage(QWidget *parent)
    : SettingsPage(parent)
    , args_(new QLineEdit)
    , argsLabel_(new QLabel)
    , color_(new QPushButton)
    , cwd_(new QLineEdit)
    , iconSize_(new QComboBox)
    , icon_(new QLineEdit)
    , label_(new QLineEdit)
    , cmd_(new QLineEdit)
    , cmdLabel_(new QLabel)
    , list_(new QListWidget)
    , longPress_(new QComboBox)
    , max_(new QDoubleSpinBox)
    , min_(new QDoubleSpinBox)
    , offArgs_(new QLineEdit)
    , offCmd_(new QLineEdit)
    , step_(new QDoubleSpinBox)
    , stateKey_(new QLineEdit)
    , steps_(new QPlainTextEdit)
    , toggle_(new QCheckBox(Texts::txt("Tecla de encendido y apagado (el teléfono muestra su estado)", "On / off key (the phone shows its state)", "Touche marche / arrêt (le téléphone montre son état)")))
    , type_(new QComboBox)
    , useValue_(new QCheckBox(Texts::txt("Acepta un número (un control deslizante, un script...)", "Accepts a number (a slider, a script...)", "Accepte un nombre (un curseur, un script...)")))
    , testResult_(new QLabel)
{
    for (const Kind &kind : Kinds)
        type_->addItem(Texts::txt(kind.es, kind.en, kind.fr), QString::fromLatin1(kind.cmd));

    iconSize_->addItem(Texts::txt("Normal", "Default", "Normal"), QString());
    iconSize_->addItem(QStringLiteral("M"), QStringLiteral("m"));
    iconSize_->addItem(QStringLiteral("L"), QStringLiteral("l"));
    iconSize_->addItem(Texts::txt("Llena la tecla", "Fills the key", "Remplit la touche"), QStringLiteral("max"));

    for (QDoubleSpinBox *box : {min_, max_})
        box->setRange(-1e12, 1e12);

    for (QDoubleSpinBox *box : {min_, max_, step_})
        box->setDecimals(6);

    step_->setRange(0.000001, 1e12);
    cmdLabel_->setText(Texts::txt("Programa o dirección", "Program or address", "Programme ou adresse"));
    argsLabel_->setText(Texts::txt("Argumentos", "Arguments", "Arguments"));
    steps_->setMaximumHeight(110);
    steps_->setPlaceholderText(Texts::txt("Un paso por línea: keys:ctrl+c, text:hola, wait:300, shortcut:otro-id", "One step per line: keys:ctrl+c, text:hello, wait:300, shortcut:other-id", "Une étape par ligne : keys:ctrl+c, text:salut, wait:300, shortcut:autre-id"));
    testResult_->setWordWrap(true);

    auto *add = new QPushButton(QStringLiteral("+"));
    auto *copy = new QPushButton(Texts::txt("Copiar", "Copy", "Copier"));
    auto *remove = new QPushButton(QStringLiteral("−"));
    auto *up = new QPushButton(QStringLiteral("↑"));
    auto *down = new QPushButton(QStringLiteral("↓"));
    auto *test = new QPushButton(Texts::txt("Probar aquí", "Try it here", "Essayer ici"));
    auto *buttons = new QHBoxLayout;

    for (QPushButton *button : {add, copy, remove, up, down})
        buttons->addWidget(button);

    auto *left = new QVBoxLayout;

    list_->setFixedWidth(210);
    left->addWidget(list_, 1);
    left->addLayout(buttons);

    auto *form = new QFormLayout;
    auto *iconRow = new QHBoxLayout;

    iconRow->addWidget(icon_);
    iconRow->addWidget(iconSize_);
    color_->setFixedWidth(60);

    auto *nameRow = new QHBoxLayout;

    nameRow->addWidget(label_, 1);
    nameRow->addWidget(color_);

    form->addRow(Texts::txt("Nombre y color", "Name and colour", "Nom et couleur"), nameRow);
    form->addRow(Texts::txt("Icono y tamaño", "Icon and size", "Icône et taille"), iconRow);
    form->addRow(Texts::txt("Hace", "Does", "Fait"), type_);
    form->addRow(cmdLabel_, cmd_);
    form->addRow(argsLabel_, args_);
    form->addRow(Texts::txt("Carpeta de trabajo", "Working folder", "Dossier de travail"), cwd_);
    form->addRow(Texts::txt("Pasos", "Steps", "Étapes"), steps_);
    form->addRow(toggle_);
    form->addRow(Texts::txt("Estado desde", "State from", "État depuis"), stateKey_);
    form->addRow(Texts::txt("Para apagar: programa", "To switch off: program", "Pour éteindre : programme"), offCmd_);
    form->addRow(Texts::txt("Para apagar: argumentos", "To switch off: arguments", "Pour éteindre : arguments"), offArgs_);
    form->addRow(Texts::txt("Pulsación larga", "Long press", "Appui long"), longPress_);
    form->addRow(useValue_);

    auto *range = new QHBoxLayout;

    range->addWidget(new QLabel(Texts::txt("Mínimo", "Min", "Min")));
    range->addWidget(min_);
    range->addWidget(new QLabel(Texts::txt("Máximo", "Max", "Max")));
    range->addWidget(max_);
    range->addWidget(new QLabel(Texts::txt("Paso", "Step", "Pas")));
    range->addWidget(step_);
    form->addRow(range);
    form->addRow(test, testResult_);

    auto *layout = new QHBoxLayout(this);

    layout->addLayout(left);
    layout->addLayout(form, 1);

    connect(list_, &QListWidget::currentRowChanged, this, &ShortcutsPage::select);
    connect(add, &QPushButton::clicked, this, &ShortcutsPage::add);
    connect(copy, &QPushButton::clicked, this, &ShortcutsPage::duplicate);
    connect(remove, &QPushButton::clicked, this, &ShortcutsPage::remove);
    connect(up, &QPushButton::clicked, this, [this] { move(-1); });
    connect(down, &QPushButton::clicked, this, [this] { move(1); });
    connect(test, &QPushButton::clicked, this, &ShortcutsPage::test);
    connect(color_, &QPushButton::clicked, this, [this]
            {
                QJsonObject *item = current();

                if (!item)
                    return;

                const QColor chosen = QColorDialog::getColor(QColor(item->value(QStringLiteral("color")).toString()), this);

                if (chosen.isValid())
                {
                    (*item)[QStringLiteral("color")] = chosen.name();
                    syncForm();
                    emit changed();
                }
            });

    for (QLineEdit *edit : {args_, cwd_, icon_, label_, cmd_, offArgs_, offCmd_, stateKey_})
        connect(edit, &QLineEdit::textEdited, this, &ShortcutsPage::edited);

    for (QCheckBox *box : {toggle_, useValue_})
        connect(box, &QCheckBox::clicked, this, &ShortcutsPage::edited);

    for (QComboBox *box : {iconSize_, longPress_, type_})
        connect(box, &QComboBox::activated, this, &ShortcutsPage::edited);

    for (QDoubleSpinBox *box : {min_, max_, step_})
        connect(box, &QDoubleSpinBox::valueChanged, this, &ShortcutsPage::edited);

    connect(steps_, &QPlainTextEdit::textChanged, this, &ShortcutsPage::edited);
}

void ShortcutsPage::load(const QJsonObject &config)
{
    items_.clear();

    for (const QJsonValue &value : config.value(QStringLiteral("shortcuts")).toArray())
        items_.append(value.toObject());

    refreshList(list_->currentRow() >= 0 ? qMin(list_->currentRow(), static_cast<int>(items_.size()) - 1) : 0);
}

void ShortcutsPage::store(QJsonObject &config) const
{
    QJsonArray array;

    for (const QJsonObject &item : items_)
        array.append(item);

    config[QStringLiteral("shortcuts")] = array;
}

QString ShortcutsPage::title() const { return Texts::txt("Atajos", "Shortcuts", "Raccourcis"); }

QString ShortcutsPage::uniqueId(const QString &label, const QStringList &taken)
{
    const QString base = ConfigStore::slug(label).isEmpty() ? QStringLiteral("atajo") : ConfigStore::slug(label);
    QString id = base;

    for (int n = 2; taken.contains(id); ++n)
        id = QStringLiteral("%1-%2").arg(base).arg(n);

    return id;
}

QJsonObject *ShortcutsPage::current()
{
    const int row = list_->currentRow();

    return row >= 0 && row < items_.size() ? &items_[row] : nullptr;
}

QStringList ShortcutsPage::ids() const
{
    QStringList out;

    for (const QJsonObject &item : items_)
        out.append(item.value(QStringLiteral("id")).toString());

    return out;
}

void ShortcutsPage::refreshList(int selectRow)
{
    const QSignalBlocker blocker(list_);

    list_->clear();

    for (const QJsonObject &item : items_)
        list_->addItem(QStringLiteral("%1 %2").arg(item.value(QStringLiteral("icon")).toString(), item.value(QStringLiteral("label")).toString()).trimmed());

    if (!items_.isEmpty())
        list_->setCurrentRow(qBound(0, selectRow, static_cast<int>(items_.size()) - 1));

    syncForm();
}

void ShortcutsPage::syncForm()
{
    const QJsonObject *item = current();
    const QSignalBlocker blockers[] = {QSignalBlocker(args_), QSignalBlocker(cwd_), QSignalBlocker(icon_), QSignalBlocker(label_), QSignalBlocker(cmd_), QSignalBlocker(offArgs_), QSignalBlocker(offCmd_), QSignalBlocker(stateKey_), QSignalBlocker(steps_), QSignalBlocker(min_), QSignalBlocker(max_), QSignalBlocker(step_)};

    loading_ = true;

    const bool has = item != nullptr;

    for (QWidget *widget : std::initializer_list<QWidget *>{args_, color_, cwd_, iconSize_, icon_, label_, cmd_, longPress_, offArgs_, offCmd_, stateKey_, steps_, toggle_, type_, useValue_, min_, max_, step_})
        widget->setEnabled(has);

    if (!has)
    {
        loading_ = false;

        return;
    }

    const QString cmd = item->value(QStringLiteral("cmd")).toString();
    int typeIndex = 0;

    for (int i = 0; i < type_->count(); ++i)
        if (!type_->itemData(i).toString().isEmpty() && type_->itemData(i).toString() == cmd)
            typeIndex = i;

    // Un builtin que esta página aún no sabe editar (`builtin:cycle`, el micrófono del teléfono) se conserva tal cual.
    const bool unknownBuiltin = cmd.startsWith(QStringLiteral("builtin:")) && typeIndex == 0;
    const QString kind = type_->itemData(typeIndex).toString();

    type_->setCurrentIndex(typeIndex);
    label_->setText(item->value(QStringLiteral("label")).toString());
    icon_->setText(item->value(QStringLiteral("icon")).toString());
    color_->setStyleSheet(colorStyle(item->value(QStringLiteral("color")).toString()));
    iconSize_->setCurrentIndex(qMax(0, iconSize_->findData(item->value(QStringLiteral("iconSize")).toString())));
    cmd_->setText(cmd);
    args_->setText(item->value(QStringLiteral("args")).toString());
    cwd_->setText(item->value(QStringLiteral("cwd")).toString());
    toggle_->setChecked(item->value(QStringLiteral("toggle")).toBool());
    stateKey_->setText(item->value(QStringLiteral("stateKey")).toString());
    offCmd_->setText(item->value(QStringLiteral("offCmd")).toString());
    offArgs_->setText(item->value(QStringLiteral("offArgs")).toString());

    QStringList steps;

    for (const QJsonValue &step : item->value(QStringLiteral("steps")).toArray())
        steps.append(step.toString());

    steps_->setPlainText(steps.join(QLatin1Char('\n')));

    longPress_->clear();
    longPress_->addItem(Texts::txt("Ninguna", "None", "Aucun"), QString());

    for (const QJsonObject &other : items_)
        if (other.value(QStringLiteral("id")) != item->value(QStringLiteral("id")))
            longPress_->addItem(other.value(QStringLiteral("label")).toString(), other.value(QStringLiteral("id")).toString());

    longPress_->setCurrentIndex(qMax(0, longPress_->findData(item->value(QStringLiteral("longPress")).toString())));

    const QJsonObject range = item->value(QStringLiteral("value")).toObject();

    useValue_->setChecked(item->value(QStringLiteral("value")).isObject());
    min_->setValue(range.value(QStringLiteral("min")).toDouble(0));
    max_->setValue(range.value(QStringLiteral("max")).toDouble(100));
    step_->setValue(range.value(QStringLiteral("step")).toDouble(1));

    // Cada tipo enseña solo lo que usa.
    const bool program = kind.isEmpty();
    const bool macro = kind == QLatin1String("builtin:macro");

    cmdLabel_->setText(Texts::txt("Programa o dirección", "Program or address", "Programme ou adresse"));
    cmd_->setVisible(program);
    cmdLabel_->setVisible(program);
    steps_->setVisible(macro);
    args_->setVisible(!macro && kind != QLatin1String("builtin:lock") && kind != QLatin1String("builtin:monitor-off") && kind != QLatin1String("builtin:mute") && !unknownBuiltin);
    argsLabel_->setVisible(args_->isVisible());
    cwd_->setVisible(program);

    if (kind == QLatin1String("builtin:keys"))
        argsLabel_->setText(Texts::txt("Teclas (ctrl+shift+m, win+d)", "Keys (ctrl+shift+m, win+d)", "Touches (ctrl+shift+m, win+d)"));
    else if (kind == QLatin1String("builtin:text"))
        argsLabel_->setText(Texts::txt("Texto", "Text", "Texte"));
    else if (kind == QLatin1String("builtin:wake"))
        argsLabel_->setText(Texts::txt("MAC y, si hace falta, difusión", "MAC and, if needed, broadcast", "MAC et, si besoin, diffusion"));
    else
        argsLabel_->setText(Texts::txt("Argumentos", "Arguments", "Arguments"));

    // El número solo lo reciben los atajos que arrancan un programa o abren una dirección.
    const bool canValue = ShortcutValues::canTake(*item);

    useValue_->setEnabled(canValue);
    min_->setEnabled(canValue && useValue_->isChecked());
    max_->setEnabled(canValue && useValue_->isChecked());
    step_->setEnabled(canValue && useValue_->isChecked());
    offCmd_->setEnabled(toggle_->isChecked());
    offArgs_->setEnabled(toggle_->isChecked());
    stateKey_->setEnabled(toggle_->isChecked());
    loading_ = false;
}

void ShortcutsPage::add()
{
    const QString label = Texts::txt("Atajo nuevo", "New shortcut", "Nouveau raccourci");

    items_.append(QJsonObject{{"id", uniqueId(label, ids())}, {"label", label}, {"icon", QStringLiteral("⭐")}, {"color", QStringLiteral("#6b7280")}, {"cmd", QString()}});
    refreshList(static_cast<int>(items_.size()) - 1);
    emit changed();
}

void ShortcutsPage::duplicate()
{
    const QJsonObject *source = current();

    if (!source)
        return;

    QJsonObject copy = *source;
    const QString label = source->value(QStringLiteral("label")).toString() + QStringLiteral(" 2");

    copy[QStringLiteral("id")] = uniqueId(label, ids());
    copy[QStringLiteral("label")] = label;
    // La pulsación larga y el ciclo apuntan a otros atajos: la copia empieza sin ellos.
    items_.insert(list_->currentRow() + 1, copy);
    refreshList(list_->currentRow() + 1);
    emit changed();
}

void ShortcutsPage::edited()
{
    QJsonObject *item = current();

    if (!item || loading_)
        return;

    put(*item, "label", label_->text());
    put(*item, "icon", icon_->text());
    put(*item, "cwd", cwd_->text());
    put(*item, "stateKey", stateKey_->text());
    put(*item, "offCmd", offCmd_->text());
    put(*item, "offArgs", offArgs_->text());
    put(*item, "iconSize", iconSize_->currentData().toString());
    put(*item, "longPress", longPress_->currentData().toString());

    const QString kind = type_->currentData().toString();

    (*item)[QStringLiteral("cmd")] = kind.isEmpty() ? cmd_->text() : kind;

    // Los argumentos de una macro no existen: sus pasos son una lista.
    if (kind == QLatin1String("builtin:macro"))
    {
        QJsonArray steps;

        for (const QString &line : steps_->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts))
            if (!line.trimmed().isEmpty())
                steps.append(line.trimmed());

        (*item)[QStringLiteral("steps")] = steps;
        item->remove(QStringLiteral("args"));
    }
    else
    {
        item->remove(QStringLiteral("steps"));
        put(*item, "args", args_->text());
    }

    if (toggle_->isChecked())
        (*item)[QStringLiteral("toggle")] = true;
    else
        item->remove(QStringLiteral("toggle"));

    if (useValue_->isChecked())
        (*item)[QStringLiteral("value")] = QJsonObject{{"min", min_->value()}, {"max", max_->value()}, {"step", step_->value()}};
    else
        item->remove(QStringLiteral("value"));

    // El nombre de la lista y los campos que dependen del tipo se refrescan sin perder el foco.
    list_->currentItem()->setText(QStringLiteral("%1 %2").arg(item->value(QStringLiteral("icon")).toString(), item->value(QStringLiteral("label")).toString()).trimmed());
    syncForm();
    emit changed();
}

void ShortcutsPage::move(int step)
{
    const int row = list_->currentRow();
    const int target = row + step;

    if (row < 0 || target < 0 || target >= items_.size())
        return;

    items_.swapItemsAt(row, target);
    refreshList(target);
    emit changed();
}

void ShortcutsPage::remove()
{
    const int row = list_->currentRow();

    if (row < 0)
        return;

    const QString id = items_[row].value(QStringLiteral("id")).toString();

    items_.removeAt(row);

    // Nadie debe quedar apuntando a un atajo que ya no existe.
    for (QJsonObject &item : items_)
    {
        if (item.value(QStringLiteral("longPress")).toString() == id)
            item.remove(QStringLiteral("longPress"));
    }

    refreshList(row);
    emit changed();
}

void ShortcutsPage::select(int) { syncForm(); }

void ShortcutsPage::test()
{
    const QJsonObject *item = current();

    if (!item)
        return;

    // Prueba lo que está en pantalla, aunque aún no se haya guardado.
    QJsonArray array;

    for (const QJsonObject &other : items_)
        array.append(other);

    const QString error = Shortcuts::run(QJsonObject{{"shortcuts", array}}, item->value(QStringLiteral("id")).toString());

    testResult_->setText(error.isEmpty() ? Texts::txt("Listo", "Done", "Fait") : error);
}
