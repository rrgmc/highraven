#include "ui/dashboard/DashboardDialog.h"

#include "ui/dashboard/DashboardStore.h"
#include "ui/style/ColourChooser.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>

namespace highraven
{

DashboardDialog::DashboardDialog(const QString &name, const QString &colour, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("dashboardDialog"));
    setWindowTitle(tr("Edit dashboard"));

    m_name = new QLineEdit(name, this);
    m_name->setMinimumWidth(260);
    m_name->selectAll();
    m_colour = new ColourChooser(this);
    m_colour->setColour(colour);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("&Name:"), m_name);
    form->addRow(tr("Colour:"), m_colour);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);

    QPushButton *ok = buttons->button(QDialogButtonBox::Ok);
    const auto check = [this, ok] { ok->setEnabled(!this->name().isEmpty()); };
    check();
    connect(m_name, &QLineEdit::textChanged, this, check);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

QString DashboardDialog::name() const
{
    return m_name->text().trimmed();
}

QString DashboardDialog::colour() const
{
    return m_colour->colour();
}

void DashboardDialog::edit(DashboardStore &store, const QString &dashboard, QWidget *parent)
{
    const Dashboard *found = store.find(dashboard);
    if (!found)
        return;
    DashboardDialog dialog(found->name, found->colour, parent);
    if (dialog.exec() == QDialog::Accepted)
        store.setDetails(dashboard, dialog.name(), dialog.colour());
}

} // namespace highraven
