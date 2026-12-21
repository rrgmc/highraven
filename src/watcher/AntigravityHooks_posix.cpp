#include "watcher/AntigravityHooks.h"

#include "watcher/PosixCommand.h"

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
