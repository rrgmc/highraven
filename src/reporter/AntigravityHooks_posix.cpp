#include "reporter/AntigravityHooks.h"

#include "reporter/PosixCommand.h"

namespace highraven
{

std::optional<QString> antigravityCommand(const QStringList &words, QString *)
{
    return posixCommand(words);
}

QStringList antigravityWords(const QString &command)
{
    return posixWords(command);
}

} // namespace highraven
