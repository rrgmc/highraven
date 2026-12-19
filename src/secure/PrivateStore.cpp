#include "secure/PrivateStore.h"

#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"

#include <QFile>
#include <QFileInfo>
#include <QThread>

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
    bool isOpen = file.open(QIODevice::ReadOnly);
    // On Windows another program that has it open for a moment can keep it from us.
    for (int attempt = 1; !isOpen && attempt < 10 && QFileInfo::exists(path); ++attempt) {
        QThread::msleep(20);
        isOpen = file.open(QIODevice::ReadOnly);
    }
    if (!isOpen) {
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
