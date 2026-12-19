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

bool write(const AppPaths &paths, const QStringList &folders, QString *error)
{
    const QJsonObject json{{"folders"_L1, QJsonArray::fromStringList(folders)}};
    return ensurePrivateFolder(paths.dataFolder(App::Reporter), error) &&
           writePrivateFile(paths.agentFoldersFile(),
                            QJsonDocument(json).toJson(QJsonDocument::Indented), error);
}

} // namespace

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
    return write(paths, folders, error);
}

void startAgentFolders(const AppPaths &paths)
{
    QString error;
    if (!QFile::exists(paths.agentFoldersFile()) && !write(paths, {}, &error))
        qWarning("cannot write the list of config folders: %s", qPrintable(error));
}

} // namespace highraven
