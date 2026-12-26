#include "watcher/ClaudeHooks.h"

#include "watcher/ShellCommand.h"

#include <QJsonArray>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Runs the program without a shell. Written by hand for the order of its members, which is the
// order of Claude Code's own examples.
std::optional<QByteArray> entry(const QStringList &words, const HookedEvent &, QString *)
{
    return R"({"type":"command","command":)" + jsonText(words.first()) + R"(,"args":)" +
           jsonTexts(words.sliced(1)) + R"(,"async":true})";
}

QStringList words(const QJsonObject &entry)
{
    const QString command = entry.value("command"_L1).toString();
    if (command.isEmpty())
        return {};
    if (const QJsonValue list = entry.value("args"_L1); list.isArray()) {
        QStringList words{command};
        for (const QJsonValue argument : list.toArray())
            words.append(argument.toString());
        return words;
    }
    return splitCommand(command).value(0); // a command line for a shell
}

} // namespace

const HooksFormat &claudeHooks()
{
    static const HooksFormat format{.agent = u"claude"_s,
                                    .file = u"settings.json"_s,
                                    .events = {{u"SessionStart"_s},
                                               {u"UserPromptSubmit"_s},
                                               {u"PermissionRequest"_s},
                                               {u"Notification"_s},
                                               {u"PostToolUse"_s},
                                               {u"PostToolUseFailure"_s},
                                               {u"Stop"_s},
                                               {u"StopFailure"_s},
                                               {u"Interrupt"_s},
                                               {u"SubagentStart"_s},
                                               {u"SubagentStop"_s},
                                               // A second and a half for all of its hooks.
                                               {.name = u"SessionEnd"_s, .spoolFirst = true}},
                                    .entry = entry,
                                    .words = words};
    return format;
}

} // namespace highraven
