#include "reporter/AgentProgram.h"

namespace highraven
{

std::optional<ChildCommand> programCommand(const QString &program, const QStringList &arguments,
                                           const QProcessEnvironment &, QString *)
{
    ChildCommand command;
    command.program = program;
    command.arguments = arguments;
    return command;
}

} // namespace highraven
