#include "ui/panels/PanelLookForm.h"

#include "dialogs/ColorChooser.h"
#include "dialogs/SwitchBox.h"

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
    m_color = new ColorChooser(this);
    m_color->setObjectName(u"panelColor"_s);
    m_color->setColor(look.color);
    m_color->setToolTip(tr("Draws the panel's border and header in it, to make it stand out."));
    addRow(tr("Color"), m_color);
    m_hidesHeader = new SwitchBox(tr("Hide the title bar"), this);
    m_hidesHeader->setObjectName(u"hidesHeader"_s);
    m_hidesHeader->setChecked(look.hidesHeader);
    m_hidesHeader->setToolTip(tr("It comes back while the mouse rests at the top edge of the "
                                 "panel, while you edit the layout, and in a maximized panel."));
    addRow(m_hidesHeader);
}

PanelLook PanelLookForm::look() const
{
    return {m_title->text().trimmed(), m_color->color(), m_hidesHeader->isChecked()};
}

} // namespace highraven
