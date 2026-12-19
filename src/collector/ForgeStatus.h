#pragma once

#include "collector/ForgeSession.h"

#include <QSet>

namespace highraven
{

// What the API gives of a session's repositories, in the order of its lines and then of its other
// pull requests. `rejected` has the entries whose token the forge refuses.
QList<RepoStatus> repoStatuses(const ForgeSession &session, const ForgeTables &tables,
                               const QSet<int> &rejected);

} // namespace highraven
