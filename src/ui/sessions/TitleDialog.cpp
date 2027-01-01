#include "ui/sessions/TitleDialog.h"

#include "protocol/Text.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

namespace highraven
{

using namespace Qt::StringLiterals;

TitleDialog::TitleDialog(const Session &session, QWidget *parent) : QDialog(parent)
{
    setObjectName(u"titleDialog"_s);
    setWindowTitle(tr("Rename Session"));
    const QString original = session.isRenamed ? session.originalTitle : session.title;

    m_title = new QLineEdit(session.title, this);
    m_title->setObjectName(u"title"_s);
    m_title->setMaxLength(int(kMaxTitle));
    m_title->setMinimumWidth(420);
    m_title->setClearButtonEnabled(true);
    // What an empty field gives.
    m_title->setPlaceholderText(original.isEmpty() ? tr("(no title)") : original);
    m_title->selectAll();

    auto *about =
        new QLabel(tr("Only High Raven shows this title. Its agent keeps its own."), this);
    about->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("&Title:"), m_title);
    if (session.isRenamed) {
        auto *was = new QLabel(original.isEmpty() ? tr("(no title)") : original, this);
        was->setObjectName(u"originalTitle"_s);
        was->setTextFormat(Qt::PlainText);
        was->setWordWrap(true);
        form->addRow(tr("Original:"), was);
        QPushButton *restore =
            buttons->addButton(tr("Restore Original"), QDialogButtonBox::ResetRole);
        restore->setObjectName(u"restoreTitle"_s);
        connect(restore, &QPushButton::clicked, this, [this] {
            m_title->clear();
            accept();
        });
    }
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(about);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

QString TitleDialog::title() const
{
    return m_title->text().simplified();
}

void TitleDialog::edit(CollectorData &data, const SessionPointer &session, QWidget *parent)
{
    TitleDialog dialog(session->session, parent);
    // Unchanged, it is no title of mine, also when the agent changed its own meanwhile.
    if (dialog.exec() == QDialog::Accepted && dialog.title() != session->session.title)
        data.setTitle(session->session.id, dialog.title());
}

} // namespace highraven
