#pragma once

#include "ui/data/PanelSettings.h"

#include <QWidget>

class QComboBox;

namespace highraven
{

// How a session list is grouped: a choice for each level, outermost first, and one more to add
// another.
class GroupEditor : public QWidget
{
    Q_OBJECT

public:
    // Without `hasAttention`, the collector is too old for levels of attention, and only groups
    // that have them already show them.
    GroupEditor(const QList<GroupLevel> &group, bool hasAttention, QWidget *parent = nullptr);

    QList<GroupLevel> group() const { return m_group; }

signals:
    void changed();

private:
    void show();
    void choose(int level, int index);

    QList<GroupLevel> m_group;
    const bool m_hasAttention;
    QList<QComboBox *> m_levels; // one for each that there can be; those not needed are hidden
};

} // namespace highraven
