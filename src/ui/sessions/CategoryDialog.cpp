#include "ui/sessions/CategoryDialog.h"

#include "ui/data/CollectorData.h"
#include "ui/style/ColourChooser.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>

namespace highraven
{

using namespace Qt::StringLiterals;

CategoryDialog::CategoryDialog(CollectorData &collector, QWidget *parent)
    : QDialog(parent), m_data(collector)
{
    setWindowTitle(tr("New category"));
    build({}, u"#3b82f6"_s);
}

CategoryDialog::CategoryDialog(CollectorData &collector, const Category &category, QWidget *parent)
    : QDialog(parent), m_data(collector), m_id(category.id)
{
    setWindowTitle(tr("Edit category"));
    build(category.name, category.colour);
}

void CategoryDialog::build(const QString &name, const QString &colour)
{
    setObjectName(u"categoryDialog"_s);
    m_name = new QLineEdit(name, this);
    m_name->setMinimumWidth(260);
    m_name->selectAll();
    m_colour = new ColourChooser(this);
    m_colour->setColour(colour);
    m_problem = new QLabel(this);
    m_problem->setObjectName(u"problem"_s);
    m_problem->setTextFormat(Qt::PlainText);
    m_problem->setWordWrap(true);
    m_problem->hide();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("&Name:"), m_name);
    form->addRow(tr("Colour:"), m_colour);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    const auto check = [this] { m_ok->setEnabled(!this->name().isEmpty()); };
    check();
    connect(m_name, &QLineEdit::textChanged, this, check);
    connect(buttons, &QDialogButtonBox::accepted, this, &CategoryDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

QString CategoryDialog::name() const
{
    return m_name->text().trimmed();
}

void CategoryDialog::save()
{
    m_ok->setEnabled(false);
    const auto done = [self = QPointer(this)](const CollectorClient::Answer &answer) {
        if (!self)
            return;
        if (answer.ok()) {
            self->accept();
            return;
        }
        self->m_problem->setText(answer.error);
        self->m_problem->show();
        self->m_ok->setEnabled(true);
    };
    if (m_id == 0)
        m_data.addCategory(name(), m_colour->colour(), done);
    else
        m_data.updateCategory(m_id, name(), m_colour->colour(), done);
}

} // namespace highraven
