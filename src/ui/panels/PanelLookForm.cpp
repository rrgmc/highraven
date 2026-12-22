#include "ui/panels/PanelLookForm.h"

#include "dialogs/ColourChooser.h"

#include <QLineEdit>

namespace highraven
{

using namespace Qt::StringLiterals;

PanelLookForm::PanelLookForm(const PanelLook &look, QWidget *parent) : CardForm(parent)
{
    m_title = new QLineEdit(look.title, this);
    m_title->setObjectName(u"panelTitle"_s);
    m_title->setMinimumWidth(260);
    m_title->setClearButtonEnabled(true);
    m_title->selectAll();
    addRow(tr("Title"), m_title);
    m_colour = new ColourChooser(this);
    m_colour->setObjectName(u"panelColour"_s);
    m_colour->setColour(look.colour);
    m_colour->setToolTip(tr("Draws the panel's border and header in it, to make it stand out."));
    addRow(tr("Colour"), m_colour);
}

PanelLook PanelLookForm::look() const
{
    return {m_title->text().trimmed(), m_colour->colour()};
}

} // namespace highraven
