#include "ui/dashboard/DashboardDialog.h"

#include "dialogs/ColorChooser.h"
#include "ui/dashboard/DashboardStore.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>

namespace highraven
{

DashboardDialog::DashboardDialog(const QString &name, const QString &color, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("dashboardDialog"));
    setWindowTitle(tr("Edit dashboard"));

    m_name = new QLineEdit(name, this);
    m_name->setMinimumWidth(260);
    m_name->selectAll();
    m_color = new ColorChooser(this);
    m_color->setColor(color);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("&Name:"), m_name);
    form->addRow(tr("Color:"), m_color);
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

QString DashboardDialog::color() const
{
    return m_color->color();
}

void DashboardDialog::edit(DashboardStore &store, const QString &dashboard, QWidget *parent)
{
    const Dashboard *found = store.find(dashboard);
    if (!found)
        return;
    DashboardDialog dialog(found->name, found->color, parent);
    if (dialog.exec() == QDialog::Accepted)
        store.setDetails(dashboard, dialog.name(), dialog.color());
}

} // namespace highraven
