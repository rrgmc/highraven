#pragma once

#include "ui/data/CollectorData.h"

#include <QSet>
#include <QString>

namespace highraven
{

// Which session to go to next, of those that wait for me (docs/design.md, "The next session that
// needs you"): the one that has waited longest and was not given yet, then all of them again.
class NextSession
{
public:
    explicit NextSession(const CollectorData &data) : m_data(data) {}

    // Its ID, or an empty text when none waits.
    QString take();

private:
    const CollectorData &m_data;
    QSet<QString> m_given; // the waits, so that a new one of the same session comes in its turn
};

} // namespace highraven
