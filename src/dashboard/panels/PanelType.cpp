#include "dashboard/panels/PanelType.h"

#include "dashboard/panels/PanelDialog.h"

#include <QHash>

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

int PanelType::hue() const
{
    return int(qHash(id(), 0) % 12) * 30;
}

QStringList toldApart(const QStringList &names)
{
    QStringList told;
    for (qsizetype i = 0; i < names.size(); ++i) {
        const QString &name = names.at(i);
        told << (names.count(name) > 1
                     ? PanelWidget::tr("%1 (%2)").arg(name).arg(names.first(i + 1).count(name))
                     : name);
    }
    return told;
}

} // namespace highraven
