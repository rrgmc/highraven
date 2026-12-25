#include "watcher/AgentEvent.h"

#include "watcher/Agent.h"
#include "watcher/HandOver.h"
#include "watcher/SessionCommand.h"

namespace highraven
{

std::optional<AgentEvent> readAgentEvent(const HandOver &handOver)
{
    if (handOver.agent == kSessionCommandAgent)
        return readSessionCommand(handOver);
    const Agent *agent = agentNamed(handOver.agent);
    auto read = agent ? agent->read(handOver) : std::nullopt;
    // What asks for that state may not be the process that runs the session.
    if (read && !read->isApprovalState)
        read->process = agent->process(handOver);
    return read;
}

void addRemoteLinks(Event &event, const QString &remoteSession)
{
    if (const Agent *agent = agentNamed(event.agent))
        agent->addRemoteLinks(event, remoteSession);
}

QString eventId(const HandOver &handOver, const char *what)
{
    return handOver.id + u'-' + QLatin1StringView(what);
}

} // namespace highraven
