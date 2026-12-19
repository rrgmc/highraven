#include "secure/PrivateStore.h"

#include "platform/core/PrivateFiles.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace highraven
{

bool writePrivate(const QString &path, const QByteArray &data, QString *error)
{
    if (!ensurePrivateFolder(QFileInfo(path).absolutePath(), error))
        return false;
    QSaveFile file(path);
    // Closed to others before the first byte is in it. On Windows the folder's list does that.
    if (!file.open(QIODevice::WriteOnly) ||
        !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
        file.write(data) != data.size() || !file.commit()) {
        *error = QStringLiteral("%1: %2").arg(path, file.errorString());
        return false;
    }
    return makePrivate(path, error);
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
