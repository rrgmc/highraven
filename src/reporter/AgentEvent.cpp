#include "reporter/AgentEvent.h"

#include "reporter/ClaudeAdapter.h"
#include "reporter/HandOver.h"
#include "reporter/SessionCommand.h"

namespace highraven
{

using namespace Qt::StringLiterals;

std::optional<AgentEvent> readAgentEvent(const HandOver &handOver)
{
    if (handOver.agent == "claude"_L1)
        return readClaudeEvent(handOver);
    if (handOver.agent == kSessionCommandAgent)
        return readSessionCommand(handOver);
    return std::nullopt;
}

void addRemoteLinks(Event &event, const QString &remoteSession)
{
    if (event.agent == "claude"_L1)
        addClaudeRemoteLinks(event, remoteSession);
}

QString eventId(const HandOver &handOver, const char *what)
{
    return handOver.id + u'-' + QLatin1StringView(what);
}

} // namespace highraven
