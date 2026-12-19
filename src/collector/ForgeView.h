#pragma once

#include "protocol/ForgeTrouble.h"
#include "protocol/Session.h"

namespace highraven
{

// What the board asks of the poller, so that the sessions it gives hold what the forges said.
class ForgeView
{
public:
    virtual ~ForgeView() = default;

    // For Session::forge.
    virtual QList<RepoStatus> statusOf(const Session &session) const = 0;
    virtual QList<ForgeTrouble> troubles() const = 0;
};

} // namespace highraven
