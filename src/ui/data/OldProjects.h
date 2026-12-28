#pragma once

#include "protocol/PillLook.h"
#include "ui/data/CollectorData.h"

#include <QHash>
#include <QSet>
#include <QString>

namespace highraven
{

// The projects that nobody works on any more, such as one that was only a test: all of their
// sessions are hidden, and none had an event in the last kProjectIsOldAfter. A project with a look
// of its own never is one, and neither is "", for the sessions without a project. The lists of
// projects to choose from leave them out (docs/design.md, "Old projects").
QSet<QString> oldProjects(const QHash<QString, SessionPointer> &sessions, const PillLooks &looks,
                          Time now);

inline constexpr auto kProjectIsOldAfter = std::chrono::days(14);

} // namespace highraven
