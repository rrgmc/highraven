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

QStringList agentFolders(const AppPaths &paths)
{
    QFile file(paths.agentFoldersFile());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QStringList folders;
    const QJsonArray all = QJsonDocument::fromJson(file.readAll())["folders"_L1].toArray();
    for (const QJsonValue &folder : all) {
        if (!folder.toString().isEmpty())
            folders.append(folder.toString());
    }
    return folders;
}

bool noteAgentFolder(const AppPaths &paths, const QString &folder, QString *error)
{
    const QString path = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
    QStringList folders = agentFolders(paths);
    if (folders.contains(path))
        return true;
    folders.append(path);
    const QJsonObject json{{"folders"_L1, QJsonArray::fromStringList(folders)}};
    return ensurePrivateFolder(paths.dataFolder(App::Reporter), error) &&
           writePrivateFile(paths.agentFoldersFile(),
                            QJsonDocument(json).toJson(QJsonDocument::Indented), error);
}

} // namespace highraven
