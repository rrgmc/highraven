#include "secure/PrivateStore.h"

#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"

#include <QFile>
#include <QFileInfo>

namespace highraven
{

bool writePrivate(const QString &path, const QByteArray &data, QString *error)
{
    return ensurePrivateFolder(QFileInfo(path).absolutePath(), error) &&
           writePrivateFile(path, data, error);
}

std::optional<QByteArray> readPrivate(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("%1: %2").arg(path, file.errorString());
        return std::nullopt;
    }
    if (!isPrivate(path)) {
        *error = QStringLiteral("%1: other users can open it, so it is not used").arg(path);
        return std::nullopt;
    }
    return file.readAll();
}

} // namespace highraven
