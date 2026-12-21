#include "ui/dashboard/PanelDialog.h"

#include "ui/style/ColourChooser.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>

namespace highraven
{

PanelDialog::PanelDialog(const QString &title, const QString &colour, const QString &filter,
                         QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("panelDialog"));
    setWindowTitle(tr("Edit panel"));

    m_title = new QLineEdit(title, this);
    m_title->setObjectName(QStringLiteral("panelTitle"));
    m_title->setMinimumWidth(260);
    m_title->setPlaceholderText(filter.isEmpty() ? tr("The panel's type")
                                                 : tr("The filter: %1").arg(filter));
    m_title->setClearButtonEnabled(true);
    m_title->selectAll();
    m_colour = new ColourChooser(this);
    m_colour->setObjectName(QStringLiteral("panelColour"));
    m_colour->setColour(colour);
    auto *note = new QLabel(tr("A colour draws the panel's border and header in it, to make it "
                               "stand out."),
                            this);
    note->setWordWrap(true);
    note->setForegroundRole(QPalette::PlaceholderText);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("&Title:"), m_title);
    form->addRow(tr("Colour:"), m_colour);
    form->addRow(QString(), note);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

QString PanelDialog::title() const
{
    return m_title->text().trimmed();
}

QString PanelDialog::colour() const
{
    return m_colour->colour();
}

} // namespace highraven
