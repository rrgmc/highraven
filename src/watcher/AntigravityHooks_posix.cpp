#include "watcher/AntigravityHooks.h"

#include "platform/core/SystemFolders.h"
#include "watcher/PosixCommand.h"

namespace highraven
{

using namespace Qt::StringLiterals;

std::optional<QString> antigravityCommand(const QStringList &words, QString *)
{
    return posixCommand(words);
}

QStringList antigravityWords(const QString &command)
{
    return posixWords(command);
}

QStringList antigravityNames()
{
    return {u"agy"_s};
}

QStringList antigravityPlaces(const QProcessEnvironment &)
{
    const QString home = homeFolder();
    return {home + u"/.local/bin/agy"_s, u"/opt/homebrew/bin/agy"_s, u"/usr/local/bin/agy"_s};
}

} // namespace highraven
