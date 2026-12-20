#include "reporter/ClaudeTools.h"

#include "reporter/Text.h"

#include <QJsonArray>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The list that the desktop app shows under the last reply.
TaskChange taskChange(const QJsonObject &input, FormatCheck &check)
{
    TaskChange change;
    const auto isWell = [&] {
        const QJsonValue items = input.value("items"_L1);
        const QJsonValue advance = input.value("advance"_L1);
        const QJsonValue done = input.value("done"_L1);
        const QJsonValue started = input.value("start"_L1);
        if (items.isArray()) {
            change.all.emplace();
            const QJsonArray all = items.toArray();
            for (const QJsonValue &item : all) {
                const QString text =
                    cleanLine(withoutLocalPaths(item["content"_L1].toString()), kMaxTask);
                const QString status = item["status"_L1].toString();
                Task task{.text = text, .status = taskStatusFromText(status), .startedAt = {}};
                if (text.isEmpty() || toText(task.status) != status)
                    return false;
                change.all->append(task);
            }
            return true;
        }
        if (done.isArray()) {
            const QJsonArray numbers = done.toArray();
            for (const QJsonValue &number : numbers) {
                if (!number.isDouble())
                    return false;
                change.completed.append(number.toInt());
            }
        }
        change.advances = advance.toBool();
        change.started = started.toInt();
        return advance.isBool() || done.isArray() || started.isDouble();
    }();
    // A list that nobody follows any more would be wrong from here on.
    if (!check.expect(Reading::TaskList, isWell, u"update_plan has no list that is known"_s))
        return {.all = QList<Task>()};
    return change;
}

void checkQuestion(ToolCall &call)
{
    if (call.tool == u"AskUserQuestion") {
        call.check.expect(Reading::Question, !askedQuestion(call).isEmpty(),
                          u"AskUserQuestion has no questions[0].question"_s);
        return;
    }
    const QJsonValue ask = call.input.value("ask"_L1);
    call.check.expect(Reading::Question,
                      ask.isString() || (ask.isUndefined() && call.input["recap"_L1].isString()),
                      u"wrap_up has no ask or recap that is a text"_s);
}

} // namespace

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
    // After EnterWorktree the hooks report the worktree as the folder.
    call.isWork = tool == u"Edit" || tool == u"MultiEdit" || tool == u"Write" ||
                  tool == u"NotebookEdit" || tool == u"EnterWorktree";
    if (tool == u"mcp__ccd_turn__update_plan")
        call.tasks = taskChange(input, call.check);
    const bool wrapsUp = tool == u"mcp__ccd_turn__wrap_up";
    // The app ticks the list off, also when the last steps were never said to be done. One that
    // stops for my answer goes on with it.
    if (wrapsUp)
        call.tasks = TaskChange{.all = {}, .closes = !input[u"blocked"].toBool()};
    if (wrapsUp || tool == u"AskUserQuestion")
        checkQuestion(call);
    if (tool == u"mcp__ccd_pr__bind_pr") { // its answer names it in words only
        call.pullRequest = input[u"url"].toString();
        call.check.expect(Reading::PullRequests, !call.pullRequest.isEmpty(),
                          u"bind_pr has no url"_s);
    }
    const bool autoMerge = tool == u"mcp__ccd_pr__set_auto_merge";
    if (autoMerge || tool == u"mcp__ccd_pr__set_monitor") {
        const QJsonValue on = input[autoMerge ? u"enabled" : u"auto_fix"];
        call.check.expect(Reading::PullRequests, on.isBool() || (!autoMerge && on.isUndefined()),
                          u"%1 has no switch that is on or off"_s.arg(tool));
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
