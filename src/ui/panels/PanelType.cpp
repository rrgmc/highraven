#include "ui/panels/PanelType.h"

#include "ui/panels/PanelDialog.h"

namespace highraven
{

void PanelWidget::edit()
{
    PanelDialog dialog(m_look.value_or(PanelLook()), window());
    if (dialog.exec() == QDialog::Accepted)
        changeLook(dialog.look());
}

void PanelWidget::changeLook(const PanelLook &look)
{
    if (!m_look || *m_look == look)
        return;
    m_look = look;
    emit lookChanged(look);
}

} // namespace highraven
