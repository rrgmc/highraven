#include "ui/sessions/GroupEditor.h"

#include "ui/style/FlowLayout.h"

#include <QComboBox>
#include <QSignalBlocker>

#include <algorithm>
#include <iterator>

namespace highraven
{

GroupEditor::GroupEditor(const QList<GroupLevel> &group, bool hasAttention, QWidget *parent)
    : QWidget(parent),
      m_group(group),
      m_hasAttention(hasAttention || group.contains(GroupLevel::Attention))
{
    auto *flow = new FlowLayout(this, 6);
    for (int level = 0; level < int(std::size(kGroupLevels)); ++level) {
        auto *box = new QComboBox(this);
        box->setObjectName(QStringLiteral("groupLevel%1").arg(level));
        // The macOS style lets a box reach out of its place in the layout, where it would be cut.
        box->setAttribute(Qt::WA_LayoutUsesWidgetRect);
        box->setAccessibleName(tr("Level %1 of the groups").arg(level + 1));
        connect(box, &QComboBox::activated, this, [this, level](int at) { choose(level, at); });
        flow->addWidget(box);
        m_levels.append(box);
    }
    QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    show();
}

// Each offers what the levels outside it do not have.
void GroupEditor::show()
{
    for (int level = 0; level < int(m_levels.size()); ++level) {
        QComboBox *box = m_levels.at(level);
        const QSignalBlocker quiet(box);
        box->clear();
        box->addItem(level == 0 ? tr("No groups") : tr("No subgroups"), -1);
        for (const GroupLevel offered : kGroupLevels) {
            const auto outer = m_group.first(std::min<qsizetype>(level, m_group.size()));
            if (outer.contains(offered) || (offered == GroupLevel::Attention && !m_hasAttention))
                continue;
            box->addItem(level == 0 ? nameOf(offered) : tr("then %1").arg(nameOf(offered)),
                         int(offered));
            if (level < m_group.size() && m_group.at(level) == offered)
                box->setCurrentIndex(box->count() - 1);
        }
        box->setVisible(level <= m_group.size());
    }
    updateGeometry();
}

void GroupEditor::choose(int level, int index)
{
    const int chosen = m_levels.at(level)->itemData(index).toInt();
    if (chosen < 0) {
        m_group.resize(std::min<qsizetype>(level, m_group.size()));
    } else {
        const auto picked = GroupLevel(chosen);
        // One that was further in comes out to here.
        m_group.removeAll(picked);
        if (level < m_group.size())
            m_group[level] = picked;
        else
            m_group.append(picked);
    }
    show();
    emit changed();
}

} // namespace highraven
