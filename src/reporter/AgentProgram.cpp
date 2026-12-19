#include "reporter/AgentProgram.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace highraven
{

using namespace Qt::StringLiterals;

QString findProgram(const QStringList &names, const QStringList &places,
                    const QProcessEnvironment &environment)
{
    QStringList folders;
    const QStringList path =
        environment.value(u"PATH"_s).split(QDir::listSeparator(), Qt::SkipEmptyParts);
    for (const QString &folder : path) {
        // Never from wherever this happens to run.
        if (QDir::isAbsolutePath(folder))
            folders.append(folder);
    }
    if (!folders.isEmpty()) {
        for (const QString &name : names) {
            if (const QString found = QStandardPaths::findExecutable(name, folders);
                !found.isEmpty())
                return found;
        }
    }
    for (const QString &place : places) {
        if (const QFileInfo file(place); file.isFile() && file.isExecutable())
            return place;
    }
    return {};
}

} // namespace highraven
