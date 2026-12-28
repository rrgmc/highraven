#include "watcher/ClaudeTools.h"

#include "watcher/Text.h"

#include <QJsonArray>
#include <QUrl>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The list that the desktop app shows under the last reply.
TaskChange taskChange(const QJsonObject &input, FormatCheck &check)
{
    const QString why = u"update_plan has no list that is known"_s;
    if (const QJsonValue items = input.value("items"_L1); items.isArray())
        return wholeList(items, {.text = "content"_L1}, check, why);
    TaskChange change;
    const auto isWell = [&] {
        const QJsonValue advance = input.value("advance"_L1);
        const QJsonValue done = input.value("done"_L1);
        const QJsonValue started = input.value("start"_L1);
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
    if (!check.expect(Reading::TaskList, isWell, why))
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
    if (tool == u"WebFetch")
        call.site = QUrl(input[u"url"].toString()).host();
    if (tool == u"mcp__ccd_turn__update_plan")
        call.tasks = taskChange(input, call.check);
    const bool wrapsUp = tool == u"mcp__ccd_turn__wrap_up";
    // The app ticks the list off, also when the last steps were never said to be done, and also
    // when it stops for my answer: then the agent may go on with it in the next turn.
    if (wrapsUp)
        call.tasks =
            TaskChange{.all = {}, .closes = true, .outlivesTurn = input[u"blocked"].toBool()};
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
    return lineToSend(question);
}

QStringList askedOptions(const ToolCall &call)
{
    if (call.tool == u"AskUserQuestion")
        return optionNames(call.input[u"questions"].toArray().at(0)[u"options"]);
    if (call.tool != u"mcp__ccd_turn__wrap_up" || askedQuestion(call).isEmpty())
        return {};
    // Its buttons. One of the app's own has the name of what it does, such as "create_pr".
    QJsonArray names;
    const QJsonArray actions = call.input[u"actions"].toArray();
    for (const QJsonValue &action : actions) {
        QString name = action[u"action"].toString().replace(u'_', u' ');
        if (name.isEmpty())
            name = action[u"label"].toString();
        else
            name[0] = name.at(0).toUpper();
        names.append(name);
    }
    return optionNames(names);
}

int askedCount(const ToolCall &call)
{
    if (call.tool == u"AskUserQuestion")
        return static_cast<int>(call.input[u"questions"].toArray().size());
    return askedQuestion(call).isEmpty() ? 0 : 1;
}

bool questionCanWait(const ToolCall &call)
{
    return call.tool == u"mcp__ccd_turn__wrap_up" && !call.input[u"blocked"].toBool();
}

bool offersArchive(const ToolCall &call)
{
    if (!questionCanWait(call) || askedQuestion(call).isEmpty())
        return false;
    // With another button there is something to decide.
    const QJsonArray actions = call.input[u"actions"].toArray();
    return actions.size() == 1 && actions.at(0)[u"action"].toString() == u"archive";
}

} // namespace highraven
