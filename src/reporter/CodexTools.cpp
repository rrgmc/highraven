#include "reporter/CodexTools.h"

#include "reporter/Text.h"

#include <QJsonArray>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The files that a patch names: "*** Update File: src/main.cpp".
QStringList filesOfPatch(const QString &patch)
{
    QStringList files;
    const QStringList lines = patch.split(u'\n');
    for (const QString &line : lines) {
        for (const QLatin1StringView mark : {"*** Add File: "_L1, "*** Update File: "_L1,
                                             "*** Delete File: "_L1, "*** Move to: "_L1}) {
            if (line.startsWith(mark))
                files.append(line.sliced(mark.size()).trimmed());
        }
    }
    files.removeDuplicates();
    return files;
}

} // namespace

ToolCall codexCall(const QString &tool, const QJsonObject &input, const QJsonValue &response)
{
    ToolCall call{.tool = tool,
                  .input = input,
                  .response = response,
                  .command = {},
                  .paths = {},
                  .pullRequest = {},
                  .waits = {}};
    const QString command = input.value("command"_L1).toString();
    if (tool == "Bash"_L1) { // in PowerShell too
        call.command = command;
        call.check.expect(Reading::ToolCalls, input.value("command"_L1).isString(),
                          u"Bash has no command"_s);
    } else if (tool == "apply_patch"_L1) {
        call.paths = filesOfPatch(command); // the whole patch, and no command
        call.isWork = true;
        call.check.expect(Reading::ToolCalls, !call.paths.isEmpty(),
                          u"apply_patch names no files"_s);
    }
    if (tool == "update_plan"_L1) { // only for who turned it on
        call.tasks = wholeList(input.value("plan"_L1), {.text = "step"_L1}, call.check,
                               u"update_plan has no plan that is known"_s);
    }
    for (const QLatin1StringView field : {"path"_L1, "file_path"_L1}) {
        if (const QString path = input.value(field).toString(); !path.isEmpty())
            call.paths.append(path);
    }
    return call;
}

QString codexQuestion(const ToolCall &call)
{
    const QJsonValue first = call.input.value("questions"_L1).toArray().at(0);
    QString question = first["question"_L1].toString();
    if (question.isEmpty())
        question = first["title"_L1].toString();
    return cleanLine(withoutLocalPaths(question));
}

} // namespace highraven
