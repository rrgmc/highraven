#include "dashboard/panels/PanelDialog.h"

#include "dashboard/panels/PanelLookForm.h"

#include <QDialogButtonBox>
#include <QVBoxLayout>

namespace highraven
{

PanelDialog::PanelDialog(const PanelLook &look, QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("panelDialog"));
    setWindowTitle(tr("Edit panel"));
    m_form = new PanelLookForm(look, this);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_form);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

PanelLook PanelDialog::look() const
{
    return m_form->look();
}

} // namespace highraven
