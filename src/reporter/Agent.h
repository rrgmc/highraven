#pragma once

#include "reporter/AgentEvent.h"
#include "reporter/Transcript.h"

#include <QList>
#include <QString>

#include <optional>

namespace highraven
{

struct HandOver;

// One kind of coding agent: what is its alone, behind one interface (docs/other-agents.md,
// "Reporter"). The rest of Reporter names no agent's hooks, tools, files or folders. There is one
// object for each, for as long as the program runs, and it keeps nothing between calls.
class Agent
{
public:
    virtual ~Agent() = default;

    // "claude", as --agent and the protocol write it.
    virtual QString name() const = 0;
    // "Claude Code", for people.
    virtual QString title() const = 0;

    // What a hook's input says. Nothing when that is nothing of a session.
    virtual std::optional<AgentEvent> read(const HandOver &handOver) const = 0;
    // Adds where the session can be opened from any computer, by its agent's ID for that; none with
    // an empty one.
    virtual void addRemoteLinks(Event &event, const QString &remoteSession) const;

    // How the transcripts that it keeps are read.
    virtual const TranscriptFormat &transcript() const = 0;

    // The project's name by its folder, when `folder`, which is clean, is in a worktree that the
    // agent made itself. Else empty.
    virtual QString projectOfWorktree(const QString &folder) const = 0;
};

QList<const Agent *> allAgents();
// Null for a name that is none of them.
const Agent *agentNamed(const QString &name);

} // namespace highraven
