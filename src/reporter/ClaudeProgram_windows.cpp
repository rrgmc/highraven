#include "reporter/ClaudeProgram.h"

#include "platform/core/SystemFolders.h"

#include <QDir>

namespace highraven
{

using namespace Qt::StringLiterals;

QStringList claudeNames()
{
    return {u"claude.exe"_s, u"claude.cmd"_s};
}

QStringList claudePlaces(const QProcessEnvironment &environment)
{
    QStringList places{homeFolder() + u"/.local/bin/claude.exe"_s};
    if (const QString data = environment.value(u"APPDATA"_s); !data.isEmpty())
        places.append(QDir::fromNativeSeparators(data) + u"/npm/claude.cmd"_s);
    return places;
}

} // namespace highraven
