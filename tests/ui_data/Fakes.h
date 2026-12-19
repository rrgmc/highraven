#pragma once

#include "../collector/TestServer.h"
#include "../support/FakeChoice.h"
#include "ui/data/CollectorData.h"

// For the tests of what the UI knows from a collector in this process.
namespace highraven::testing
{

// Quick, so that the tests need not wait.
inline LiveStream::Timing quickStream()
{
    LiveStream::Timing timing;
    timing.gather = std::chrono::milliseconds(5);
    return timing;
}

inline CollectorClient::Timing quickClient()
{
    CollectorClient::Timing timing;
    timing.firstRetry = std::chrono::milliseconds(20);
    timing.lastRetry = std::chrono::milliseconds(100);
    timing.firstAnswer = std::chrono::seconds(1);
    return timing;
}

// A session as a collector would tell it.
inline Session madeSession(const QString &id, SessionState state = SessionState::Working,
                           const QString &project = QStringLiteral("example/shop"),
                           const QString &machine = QStringLiteral("laptop"))
{
    Session session;
    session.id = id;
    session.agent = QStringLiteral("claude");
    session.machine = machine;
    session.account = QStringLiteral("work");
    session.project = project;
    session.title = QStringLiteral("Session ") + id;
    session.state = state;
    session.startedAt = currentTime() - std::chrono::hours(2);
    session.lastEventAt = session.stateSince = currentTime() - std::chrono::minutes(5);
    return session;
}

} // namespace highraven::testing
