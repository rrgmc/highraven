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
    QString why;
    // On Windows another program that replaces it, or has it open for a moment, can keep it from
    // us.
    for (int attempt = 0; attempt < 10; ++attempt) {
        if (attempt > 0)
            QThread::msleep(20);
        QFile file(path);
        const bool isThere = file.exists();
        why.clear();
        // First, as one from a backup may not open until it is the user's again.
        if (isThere && !isPrivate(path) && !claimRestored(path, &why)) {
            if (why.isEmpty())
                why = QStringLiteral("%1: other users can open it, so it is not used").arg(path);
            continue;
        }
        if (file.open(QIODevice::ReadOnly))
            return file.readAll();
        why = QStringLiteral("%1: %2").arg(path, file.errorString());
        if (!isThere)
            break;
    }
    *error = why;
    return std::nullopt;
}

} // namespace highraven
