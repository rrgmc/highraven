#include "reporter/CodexHooks.h"

#include "platform/core/SystemFolders.h"
#include "reporter/PosixCommand.h"

namespace highraven
{

using namespace Qt::StringLiterals;

std::optional<QString> codexCommand(const QStringList &words, QString *)
{
    return posixCommand(words);
}

QStringList codexWords(const QString &command)
{
    return posixWords(command);
}

QStringList codexNames()
{
    return {u"codex"_s};
}

QStringList codexPlaces(const QProcessEnvironment &)
{
    const QString home = homeFolder();
    return {home + u"/.local/bin/codex"_s, u"/opt/homebrew/bin/codex"_s, u"/usr/local/bin/codex"_s};
}

} // namespace highraven
