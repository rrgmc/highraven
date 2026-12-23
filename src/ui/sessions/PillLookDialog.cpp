#include "ui/sessions/PillLookDialog.h"

#include "dialogs/DialogParts.h"
#include "ui/rows/FieldPills.h"
#include "ui/rows/PartsWidget.h"
#include "ui/sessions/IconPicker.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace highraven
{

using namespace Qt::StringLiterals;

PillLookDialog::PillLookDialog(const SessionField &field, const PillLook &look, QWidget *parent)
    : QDialog(parent), m_field(field), m_icon(look.icon)
{
    setObjectName(u"pillLookDialog"_s);
    setWindowTitle(tr("Customize Pill"));
    auto *intro = dialogs::makeText(
        this, u"intro"_s,
        tr("How this pill looks in the lists of sessions. Its tooltip always has the full name."));
    auto *name = dialogs::makeText(this, u"fullName"_s,
                                   FieldPills::faceOf(field, {}).text); // as with no look
    m_preview = new PartsWidget(this);
    m_preview->setObjectName(u"preview"_s);

    m_choose = new QPushButton(tr("&Choose…"), this);
    m_choose->setObjectName(u"choose"_s);
    m_choose->setAutoDefault(false);
    m_ownIcon = new QPushButton(tr("Use &Default"), this);
    m_ownIcon->setObjectName(u"ownIcon"_s);
    m_ownIcon->setAutoDefault(false);
    auto *icons = new QHBoxLayout;
    icons->addWidget(m_choose);
    icons->addWidget(m_ownIcon);
    icons->addStretch(1);

    m_showsName = new QRadioButton(tr("&Full name"), this);
    m_showsName->setObjectName(u"showsName"_s);
    m_showsText = new QRadioButton(tr("&Short text:"), this);
    m_showsText->setObjectName(u"showsText"_s);
    m_showsIcon = new QRadioButton(tr("&Icon only"), this);
    m_showsIcon->setObjectName(u"showsIcon"_s);
    m_text = new QLineEdit(look.text, this);
    m_text->setObjectName(u"text"_s);
    m_text->setAccessibleName(tr("Short text"));
    m_text->setMaxLength(PillLook::kMostText);
    auto *text = new QHBoxLayout;
    text->addWidget(m_showsText);
    text->addWidget(m_text, 1);
    auto *shows = new QVBoxLayout;
    shows->addWidget(m_showsName);
    shows->addLayout(text);
    shows->addWidget(m_showsIcon);
    (look.shows == PillLook::Shows::Text   ? m_showsText
     : look.shows == PillLook::Shows::Icon ? m_showsIcon
                                           : m_showsName)
        ->setChecked(true);

    auto *form = new QFormLayout;
    form->addRow(tr("Name:"), name);
    form->addRow(tr("Preview:"), m_preview);
    form->addRow(tr("Icon:"), icons);
    form->addRow(tr("Shows:"), shows);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addLayout(form);
    layout->addStretch(1);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_choose, &QPushButton::clicked, this, &PillLookDialog::chooseIcon);
    connect(m_ownIcon, &QPushButton::clicked, this, [this] { setIcon({}); });
    for (const QRadioButton *button : {m_showsName, m_showsText, m_showsIcon})
        connect(button, &QRadioButton::toggled, this, &PillLookDialog::update);
    connect(m_showsText, &QRadioButton::clicked, m_text, qOverload<>(&QWidget::setFocus));
    // Writing one means it.
    connect(m_text, &QLineEdit::textEdited, this, [this] {
        m_showsText->setChecked(true);
        update();
    });
    update();
    resize(420, sizeHint().height());
    dialogs::fit(this);
}

PillLook PillLookDialog::look() const
{
    return {m_icon,
            m_showsText->isChecked()   ? PillLook::Shows::Text
            : m_showsIcon->isChecked() ? PillLook::Shows::Icon
                                       : PillLook::Shows::Name,
            m_text->text().trimmed()};
}

void PillLookDialog::chooseIcon()
{
    auto *picker = new IconPicker(m_icon, this);
    picker->setAttribute(Qt::WA_DeleteOnClose);
    connect(picker, &QDialog::accepted, this, [this, picker] { setIcon(picker->icon()); });
    picker->open();
}

void PillLookDialog::setIcon(const QString &icon)
{
    m_icon = icon;
    update();
}

void PillLookDialog::update()
{
    m_ownIcon->setEnabled(!m_icon.isEmpty());
    // A short text that says nothing would show the full name.
    m_ok->setEnabled(!m_showsText->isChecked() || !m_text->text().trimmed().isEmpty());
    PillLooks looks;
    looks.set(toText(m_field.level), m_field.text, look());
    m_preview->setArrange([field = m_field, looks](int width, const RowStyle &style) {
        RowDrawing drawing;
        drawing.height = style.lineHeight();
        RowLine line(drawing, style, 0, width, 0, drawing.height);
        FieldPills::add(line, {field}, looks);
        return drawing;
    });
}

} // namespace highraven
