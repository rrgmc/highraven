#include "reporter/Agent.h"

#include "reporter/AntigravityAdapter.h"
#include "reporter/ClaudeAdapter.h"
#include "reporter/CodexAdapter.h"

namespace highraven
{

void Agent::addRemoteLinks(Event &, const QString &) const {}

QList<const Agent *> allAgents()
{
    return {&claudeAgent(), &codexAgent(), &antigravityAgent()};
}

const Agent *agentNamed(const QString &name)
{
    const QList<const Agent *> agents = allAgents();
    for (const Agent *agent : agents) {
        if (agent->name() == name)
            return agent;
    }
    return nullptr;
}

} // namespace highraven
