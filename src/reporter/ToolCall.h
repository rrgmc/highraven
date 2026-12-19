#pragma once

#include "reporter/CiWaits.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

namespace highraven
{

// One call of a tool, as the agent's hook describes it, and what the agent's adapter knows of it.
// A tool's name means something only to its adapter, except that of an MCP server's, which every
// agent writes as mcp__<server>__<tool>.
struct ToolCall {
    QString tool;
    QJsonObject input{};
    QJsonValue response{};

    QString command{}; // of a shell: its command line
    // The files and folders that the call reads or edits, as the agent wrote them.
    QStringList paths{};
    QString pullRequest{};       // a link that the call makes the session's, whatever it answers
    QList<CiWaitChange> waits{}; // those on CI that the tool itself turns on or off

    // Every text in the response, what a command wrote to stdout before what it wrote to stderr.
    QStringList responseTexts() const;
};

} // namespace highraven
