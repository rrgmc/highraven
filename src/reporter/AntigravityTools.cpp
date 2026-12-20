#include "reporter/AntigravityTools.h"

#include "reporter/Text.h"

#include <QJsonArray>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// What the agent needs, beyond the wait that it names, to say that it goes on. A quarter of a
// second was seen.
constexpr auto kMargin = 5s;

} // namespace

ToolCall antigravityCall(const QJsonObject &toolCall, const QJsonValue &result)
{
    ToolCall call{.tool = toolCall.value("name"_L1).toString(),
                  .input = toolCall.value("args"_L1).toObject(),
                  .response = result,
                  .command = {},
                  .paths = {},
                  .pullRequest = {},
                  .waits = {}};
    if (call.tool == "call_mcp_tool"_L1) {
        // Named as everywhere else, since the name says what it does.
        const QString server = call.input.value("ServerName"_L1).toString();
        const QString tool = call.input.value("ToolName"_L1).toString();
        if (!server.isEmpty() && !tool.isEmpty()) {
            call.tool = u"mcp__%1__%2"_s.arg(server, tool);
            call.input = call.input.value("Arguments"_L1).toObject();
        }
        return call;
    }
    if (call.tool == "run_command"_L1) {
        call.command = call.input.value("CommandLine"_L1).toString();
        call.check.expect(Reading::ToolCalls, !call.command.isEmpty(),
                          u"run_command has no CommandLine"_s);
    } else if (call.tool == "read_file"_L1 || call.tool == "write_file"_L1 ||
               call.tool == "edit_file"_L1) {
        const QString path = call.input.value("Path"_L1).toString();
        if (call.check.expect(Reading::ToolCalls, !path.isEmpty(),
                              u"%1 has no Path"_s.arg(call.tool)))
            call.paths.append(path);
        call.isWork = call.tool != "read_file"_L1;
    } else if (call.tool == "update_steps"_L1) {
        call.tasks =
            wholeList(call.input.value("steps"_L1), {.text = "title"_L1, .completed = "done"_L1},
                      call.check, u"update_steps has no steps that are known"_s);
    }
    return call;
}

QString antigravityQuestion(const ToolCall &call)
{
    const QJsonValue first = call.input.value("questions"_L1).toArray().at(0);
    return cleanLine(withoutLocalPaths(first["question"_L1].toString()));
}

QString antigravityReview(const ToolCall &call)
{
    const QJsonValue about = call.input.value("ArtifactMetadata"_L1);
    if (!about["RequestFeedback"_L1].toBool())
        return {};
    const QString path = call.paths.value(0);
    const QString name = path.sliced(std::max(path.lastIndexOf(u'/'), path.lastIndexOf(u'\\')) + 1);
    return name.isEmpty() ? u"Please review the plan"_s : cleanLine(u"Please review "_s + name);
}

std::chrono::milliseconds antigravityPatience(const ToolCall &call)
{
    const QJsonValue wait = call.input.value("WaitMsBeforeAsync"_L1);
    if (call.command.isEmpty() || !wait.isDouble() || wait.toDouble() < 0)
        return 0ms;
    const double most = std::chrono::milliseconds(1h).count();
    return std::chrono::milliseconds(qint64(std::min(wait.toDouble(), most))) + kMargin;
}

} // namespace highraven
