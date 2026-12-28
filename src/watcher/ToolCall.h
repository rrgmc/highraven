#pragma once

#include "watcher/CiWaits.h"
#include "watcher/FormatCheck.h"
#include "watcher/TaskList.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

#include <optional>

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
    // Whether it edits them, or moves the session to its folder, and does not only read.
    bool isWork = false;
    QString site{};              // the host of the web page that it opens
    QString pullRequest{};       // a link that the call makes the session's, whatever it answers
    QList<CiWaitChange> waits{}; // those on CI that the tool itself turns on or off
    std::optional<TaskChange> tasks{}; // when it changes the agent's list of its work
    FormatCheck check{};               // of what the adapter looked for in it

    // Every text in the response, what a command wrote to stdout before what it wrote to stderr.
    QStringList responseTexts() const;
};

} // namespace highraven
