

// own
#include <PairRequestDialog.hpp>
#include <Texts.hpp>

// qt
#include <QDateTime>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

PairRequestDialog::PairRequestDialog(PairRequests &requests, const PairRequests::Pending &pending, QWidget *parent)
    : QDialog(parent)
    , id_(pending.id)
    , requests_(requests)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(Texts::txt("Emparejar un teléfono", "Pair a phone", "Associer un téléphone"));

    auto *layout = new QVBoxLayout(this);
    auto *text = new QLabel(Texts::txt("«%1» quiere emparejarse con este PC.\nAcepta solo si el teléfono muestra este mismo número.", "\"%1\" wants to pair with this PC.\nAccept only if the phone shows this same number.", "« %1 » veut s'associer à ce PC.\nAcceptez seulement si le téléphone affiche ce même numéro.").arg(pending.name));
    auto *code = new QLabel(spaced(pending.code));
    auto *buttons = new QDialogButtonBox;
    QPushButton *accept = buttons->addButton(Texts::txt("Aceptar", "Accept", "Accepter"), QDialogButtonBox::AcceptRole);
    QPushButton *reject = buttons->addButton(Texts::txt("Rechazar", "Reject", "Refuser"), QDialogButtonBox::RejectRole);

    // El nombre viene del teléfono: se muestra como texto plano, nunca como HTML.
    text->setTextFormat(Qt::PlainText);
    text->setWordWrap(true);
    code->setAlignment(Qt::AlignCenter);
    code->setTextFormat(Qt::PlainText);

    QFont font = code->font();

    font.setPointSize(font.pointSize() * 3);
    font.setBold(true);
    code->setFont(font);

    layout->addWidget(text);
    layout->addWidget(code);
    layout->addWidget(buttons);
    reject->setDefault(true);

    connect(accept, &QPushButton::clicked, this, [this]
    {
        requests_.accept(id_, QDateTime::currentMSecsSinceEpoch());
        close();
    });
    connect(reject, &QPushButton::clicked, this, [this]
    {
        requests_.reject(id_);
        close();
    });
    // Que termine por otro lado (venció, o la consulta del teléfono la cerró): el aviso se va.
    connect(&requests_, &PairRequests::finished, this, [this](const QString &id)
    {
        if (id == id_)
            close();
    });
}

QString PairRequestDialog::spaced(const QString &code) { return code.size() == 6 ? code.left(3) + QLatin1Char(' ') + code.mid(3) : code; }
