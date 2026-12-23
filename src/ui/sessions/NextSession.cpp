#include "ui/sessions/NextSession.h"

#include "protocol/SessionStatus.h"

#include <algorithm>
#include <tuple>
#include <vector>

namespace highraven
{

namespace
{

struct Waiting {
    bool canOnlyWait; // a limit is not over yet, so there is nothing to do there
    Time since;
    QString id;

    // The same as long as the session waits for the same thing.
    QString wait() const { return id + u'@' + timeToText(since); }
};

} // namespace

QString NextSession::take()
{
    const Time now = m_data.asOf();
    std::vector<Waiting> waiting;
    for (const SessionPointer &known : m_data.sessions()) {
        const Session &session = known->session;
        if (session.archived || session.stale || !dependsOnMe(session))
            continue;
        const bool hasLimit =
            session.state == SessionState::Error && session.failure && session.failure->until > now;
        waiting.push_back(
            {hasLimit, session.stuck ? session.lastEventAt : session.stateSince, session.id});
    }
    if (waiting.empty()) {
        m_given.clear();
        return {};
    }
    std::ranges::sort(waiting, {}, [](const Waiting &one) {
        return std::tuple(one.canOnlyWait, one.since, one.id);
    });
    auto next = std::ranges::find_if(
        waiting, [this](const Waiting &one) { return !m_given.contains(one.wait()); });
    if (next == waiting.end()) {
        m_given.clear();
        next = waiting.begin();
    }
    m_given.insert(next->wait());
    return next->id;
}

} // namespace highraven
