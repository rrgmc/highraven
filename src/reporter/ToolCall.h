#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

namespace highraven
{

// One call of a tool, as the agent's hook describes it.
struct ToolCall {
    QString tool;
    QJsonObject input;
    QJsonValue response;

    // The command line of a Bash or PowerShell call, or empty.
    QString shellCommand() const;
    // Every text in the response, what a command wrote to stdout before what it wrote to stderr.
    QStringList responseTexts() const;
};

} // namespace highraven
