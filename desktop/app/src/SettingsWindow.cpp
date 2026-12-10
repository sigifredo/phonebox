

// own
#include <ConnectionPage.hpp>
#include <DisplayPage.hpp>
#include <GeneralPage.hpp>
#include <PagesPage.hpp>
#include <SettingsWindow.hpp>
#include <ShortcutsPage.hpp>
#include <Texts.hpp>

// qt
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QMessageBox>
#include <QVBoxLayout>

SettingsWindow::SettingsWindow(Agent &agent, QWidget *parent)
    : QWidget(parent)
    , agent_(agent)
    , discard_(new QPushButton(Texts::txt("Descartar", "Discard", "Annuler")))
    , message_(new QLabel)
    , save_(new QPushButton(Texts::txt("Guardar", "Save", "Enregistrer")))
    , sidebar_(new QListWidget)
    , stack_(new QStackedWidget)
{
    discard_->setObjectName(QStringLiteral("discard"));
    save_->setObjectName(QStringLiteral("save"));
    setWindowTitle(Texts::txt("Ajustes de PhoneBox", "PhoneBox settings", "Réglages de PhoneBox"));
    setWindowIcon(QIcon(QStringLiteral(":/assets/phonebox.ico")));
    resize(1200, 700);

    sidebar_->setFixedWidth(180);
    message_->setWordWrap(true);

    auto *footer = new QHBoxLayout;

    footer->addWidget(message_, 1);
    footer->addWidget(discard_);
    footer->addWidget(save_);

    auto *right = new QVBoxLayout;

    right->addWidget(stack_, 1);
    right->addLayout(footer);

    auto *layout = new QHBoxLayout(this);

    layout->addWidget(sidebar_);
    layout->addLayout(right, 1);

    add(new GeneralPage);
    add(new ConnectionPage(agent_));
    add(new PagesPage);
    add(new DisplayPage);
    add(new ShortcutsPage);

    connect(sidebar_, &QListWidget::currentRowChanged, stack_, &QStackedWidget::setCurrentIndex);
    connect(save_, &QPushButton::clicked, this, &SettingsWindow::save);
    connect(discard_, &QPushButton::clicked, this, &SettingsWindow::discard);
    // Un cambio hecho por fuera (a mano, o por otra ventana) aparece solo, mientras no haya cambios sin guardar aquí.
    connect(&timer_, &QTimer::timeout, this, [this]
            {
                if (!dirty_ && agent_.config().version() != version_)
                    reload();
            });
    timer_.start(2000);

    sidebar_->setCurrentRow(0);
    reload();
}

void SettingsWindow::present()
{
    if (!dirty_)
        reload();

    show();
    raise();
    activateWindow();
}

void SettingsWindow::closeEvent(QCloseEvent *event)
{
    if (dirty_)
    {
        const auto answer = QMessageBox::question(this, windowTitle(), Texts::txt("Hay cambios sin guardar. ¿Los descartas?", "There are unsaved changes. Discard them?", "Des modifications ne sont pas enregistrées. Les annuler ?"));

        if (answer != QMessageBox::Yes)
        {
            event->ignore();

            return;
        }

        reload();
    }

    event->accept();
}

void SettingsWindow::add(SettingsPage *page)
{
    pages_.append(page);
    stack_->addWidget(page);
    sidebar_->addItem(page->title());
    connect(page, &SettingsPage::changed, this, &SettingsWindow::markDirty);
}

void SettingsWindow::reload()
{
    draft_ = agent_.config().get();
    version_ = agent_.config().version();

    for (SettingsPage *page : pages_)
        page->load(draft_);

    dirty_ = false;
    discard_->setEnabled(false);
    save_->setEnabled(false);
    showMessage({});
}

void SettingsWindow::showMessage(const QString &text) { message_->setText(text); }

void SettingsWindow::discard() { reload(); }

void SettingsWindow::markDirty()
{
    dirty_ = true;
    discard_->setEnabled(true);
    save_->setEnabled(true);
    showMessage(Texts::txt("Cambios sin guardar", "Unsaved changes", "Modifications non enregistrées"));
}

void SettingsWindow::save()
{
    QJsonObject next = draft_;

    for (const SettingsPage *page : pages_)
        page->store(next);

    const QString error = agent_.config().save(QJsonDocument(next).toJson(QJsonDocument::Compact), version_);

    if (!error.isEmpty())
    {
        showMessage(error);
        QMessageBox::warning(this, windowTitle(), error);

        return;
    }

    reload();
    showMessage(Texts::txt("Guardado. El teléfono recibe los cambios solo.", "Saved. The phone picks up the changes by itself.", "Enregistré. Le téléphone reçoit les changements tout seul."));
}
