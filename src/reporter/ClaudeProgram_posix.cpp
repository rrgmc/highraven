#include "reporter/ClaudeProgram.h"

#include "platform/core/SystemFolders.h"

namespace highraven
{

using namespace Qt::StringLiterals;

QStringList claudeNames()
{
    return {u"claude"_s};
}

QStringList claudePlaces(const QProcessEnvironment &)
{
    const QString home = homeFolder();
    return {home + u"/.local/bin/claude"_s, home + u"/.claude/local/claude"_s,
            u"/opt/homebrew/bin/claude"_s, u"/usr/local/bin/claude"_s};
}

std::optional<ChildCommand> programCommand(const QString &program, const QStringList &arguments,
                                           const QProcessEnvironment &, QString *)
{
    ChildCommand command;
    command.program = program;
    command.arguments = arguments;
    return command;
}

} // namespace highraven
