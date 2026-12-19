#include "reporter/AgentEvent.h"

#include "reporter/Agent.h"
#include "reporter/HandOver.h"
#include "reporter/SessionCommand.h"

namespace highraven
{

std::optional<AgentEvent> readAgentEvent(const HandOver &handOver)
{
    if (handOver.agent == kSessionCommandAgent)
        return readSessionCommand(handOver);
    const Agent *agent = agentNamed(handOver.agent);
    auto read = agent ? agent->read(handOver) : std::nullopt;
    if (read)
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
