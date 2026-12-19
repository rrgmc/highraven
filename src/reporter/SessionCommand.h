#pragma once

#include "reporter/AgentEvent.h"
#include "reporter/HandOver.h"

#include <QStringList>

namespace highraven
{

// What a session sends by running one of our commands: its summary, or a pull request to link. It
// takes the same way as a hook's event, the spool included, so it keeps its place among them and is
// not lost while Reporter does not run. These two write and read what is handed over.

// HandOver::agent of a command. The agent of the session it speaks for is in the input.
inline constexpr QLatin1StringView kSessionCommandAgent{"highraven"};

struct SessionCommand {
    QString agent; // the session's: "claude"
    QString sessionId;
    QString account;
    QString folder; // where the command was run

    // One of these.
    QString summary;
    QStringList pullRequests;

    // With an ID and a time of its own.
    HandOver handOver() const;
};

std::optional<AgentEvent> readSessionCommand(const HandOver &handOver);

} // namespace highraven
