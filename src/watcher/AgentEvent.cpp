#include "watcher/AgentEvent.h"

#include "watcher/Agent.h"
#include "watcher/HandOver.h"
#include "watcher/SessionCommand.h"
#include "watcher/Skill.h"
#include "watcher/Text.h"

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

void setPrompt(AgentEvent &read, const QString &prompt)
{
    const OurSkill skill = ourSkillIn(prompt);
    read.prompt = prompt;
    read.report = skill.report;
    read.isForReport = skill.isOurs;
    read.event.forReport = skill.isOurs;
    read.event.title = skill.isOurs ? QString() : promptTitle(prompt);
    read.event.titleSource = skill.isOurs ? TitleSource::None : TitleSource::Prompt;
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
