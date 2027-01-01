#include "ui/rows/FilterIcons.h"

#include "ui/data/PanelSettings.h"
#include "ui/data/SessionListModel.h"
#include "ui/rows/FieldPills.h"
#include "ui/style/IconLibrary.h"

#include <QPainter>

namespace highraven::filtericons
{

PillFace faceOf(SessionFilter::Field SessionFilter::*field, const QString &value,
                const PillLooks &looks, const AttentionChoices &choices)
{
    if (field == &SessionFilter::active)
        return {{}, icons::Icon::ActiveNow, {}, {}};
    if (field == &SessionFilter::switches) {
        const AttentionChoice *one = choices.switchOf(value);
        return {{}, icons::Icon::Level, one ? one->icon : QString(), {}};
    }
    if (field == &SessionFilter::attention) {
        for (const AttentionChoice &level : choices.levels) {
            if (level.id == value || (level.isDefault && value.isEmpty()))
                return {{}, icons::Icon::Level, level.icon, {}};
        }
        return {{}, icons::Icon::Level, {}, {}};
    }
    for (const GroupLevel level : kPillLevels) {
        if (field == filterFieldOf(level) && !value.isEmpty())
            return FieldPills::faceOf({level, value}, looks);
    }
    return {};
}

void paint(QPainter &painter, const QRectF &rect, const PillFace &face, const QColor &ink,
           const RowStyle &style)
{
    if (!iconlibrary::paint(painter, rect, face.chosenIcon, ink,
                            style.palette().color(QPalette::Base)))
        icons::paint(painter, rect, face.icon, ink);
}

} // namespace highraven::filtericons
