#include "reporter/ClaudeTools.h"

#include "reporter/Text.h"

#include <QJsonArray>

namespace highraven
{

ToolCall claudeCall(const QString &tool, const QJsonObject &input, const QJsonValue &response)
{
    ToolCall call{.tool = tool, .input = input, .response = response};
    if (tool == u"Bash" || tool == u"PowerShell")
        call.command = input[u"command"].toString();
    for (const QLatin1StringView field : {QLatin1StringView("file_path"), QLatin1StringView("path"),
                                          QLatin1StringView("notebook_path")}) {
        if (const QString path = input[field].toString(); !path.isEmpty())
            call.paths.append(path);
    }
    if (tool == u"mcp__ccd_pr__bind_pr") // its answer names it in words only
        call.pullRequest = input[u"url"].toString();
    const bool autoMerge = tool == u"mcp__ccd_pr__set_auto_merge";
    if (autoMerge || tool == u"mcp__ccd_pr__set_monitor") {
        const QJsonValue on = input[autoMerge ? u"enabled" : u"auto_fix"];
        if (on.isBool()) // a monitor can be of the comments alone
            call.waits.append({on.toBool(),
                               {autoMerge ? CiWait::Kind::AutoMerge : CiWait::Kind::Monitor,
                                firstPullRequest({input[u"url"].toString()})}});
    }
    return call;
}

QString askedQuestion(const ToolCall &call)
{
    QString question;
    if (call.tool == u"mcp__ccd_turn__wrap_up")
        question = call.input[u"ask"].toString();
    else if (call.tool == u"AskUserQuestion")
        question = call.input[u"questions"].toArray().at(0)[u"question"].toString();
    return cleanLine(withoutLocalPaths(question));
}

} // namespace highraven
