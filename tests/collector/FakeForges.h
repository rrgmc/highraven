#pragma once

#include "collector/ForgeView.h"

namespace highraven::testing
{

// What the forges would say, as a test sets it.
class FakeForges : public ForgeView
{
public:
    QList<RepoStatus> statusOf(const Session &session) const override
    {
        return statuses.value(session.id);
    }
    QList<ForgeTrouble> troubles() const override { return trouble; }

    QHash<QString, QList<RepoStatus>> statuses; // by session
    QList<ForgeTrouble> trouble;
};

} // namespace highraven::testing
