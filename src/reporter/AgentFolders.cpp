#include "reporter/AgentFolders.h"

#include "platform/core/AppPaths.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// A path that stands alone is Claude's: there was no other agent at first.
const QString kFirstAgent = u"claude"_s;

bool write(const AppPaths &paths, const QList<AgentFolder> &folders, QString *error)
{
    QJsonArray list;
    for (const AgentFolder &folder : folders) {
        if (folder.agent == kFirstAgent)
            list.append(folder.path);
        else
            list.append(QJsonObject{{"agent"_L1, folder.agent}, {"path"_L1, folder.path}});
    }
    return ensurePrivateFolder(paths.dataFolder(App::Reporter), error) &&
           writePrivateFile(
               paths.agentFoldersFile(),
               QJsonDocument(QJsonObject{{"folders"_L1, list}}).toJson(QJsonDocument::Indented),
               error);
}

} // namespace

QList<AgentFolder> agentFolders(const AppPaths &paths)
{
    QFile file(paths.agentFoldersFile());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QList<AgentFolder> folders;
    const QJsonArray all = QJsonDocument::fromJson(file.readAll())["folders"_L1].toArray();
    for (const QJsonValue &folder : all) {
        const AgentFolder found = folder.isString() ? AgentFolder{kFirstAgent, folder.toString()}
                                                    : AgentFolder{folder["agent"_L1].toString(),
                                                                  folder["path"_L1].toString()};
        if (!found.agent.isEmpty() && !found.path.isEmpty())
            folders.append(found);
    }
    return folders;
}

bool noteAgentFolder(const AppPaths &paths, const AgentFolder &folder, QString *error)
{
    const AgentFolder clean{folder.agent,
                            QDir::cleanPath(QFileInfo(folder.path).absoluteFilePath())};
    QList<AgentFolder> folders = agentFolders(paths);
    if (folders.contains(clean))
        return true;
    folders.append(clean);
    return write(paths, folders, error);
}

void startAgentFolders(const AppPaths &paths)
{
    QString error;
    if (!QFile::exists(paths.agentFoldersFile()) && !write(paths, {}, &error))
        qWarning("cannot write the list of config folders: %s", qPrintable(error));
}

} // namespace highraven
