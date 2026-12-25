#include "ui/sessions/AttentionNoteDialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

AttentionNoteDialog::AttentionNoteDialog(const QString &note, bool isMixed, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(u"attentionNoteDialog"_s);
    setWindowTitle(tr("Note"));

    m_note = new QLineEdit(note, this);
    m_note->setObjectName(u"note"_s);
    m_note->setMaxLength(SessionAttention::kMaxNote);
    m_note->setMinimumWidth(380);
    m_note->setClearButtonEnabled(true);
    m_note->setPlaceholderText(isMixed ? tr("The sessions have different notes")
                                       : tr("Such as: waits for the design team"));
    m_note->selectAll();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("&Note:"), m_note);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

QString AttentionNoteDialog::note() const
{
    return m_note->text().simplified();
}

void AttentionNoteDialog::edit(CollectorData &data, const QList<SessionPointer> &sessions,
                               QWidget *parent)
{
    const auto noteOf = [](const SessionPointer &known) {
        return known->session.attention ? known->session.attention->note : QString();
    };
    if (sessions.isEmpty())
        return;
    const QString first = noteOf(sessions.first());
    const bool isMixed = std::ranges::any_of(
        sessions, [&](const SessionPointer &known) { return noteOf(known) != first; });
    const QString before = isMixed ? QString() : first;
    AttentionNoteDialog dialog(before, isMixed, parent);
    if (dialog.exec() != QDialog::Accepted || dialog.note() == before)
        return;
    for (const SessionPointer &known : sessions) {
        // Its level can have changed or ended while the window was open. The copy does not have
        // every session, such as an archived one.
        const SessionPointer latest = data.find(known->session.id);
        const auto &attention = (latest ? latest : known)->session.attention;
        if (attention)
            data.setAttention(known->session.id, attention->level, dialog.note());
    }
}

} // namespace highraven
