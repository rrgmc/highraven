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
           mayHoldSecret(path, error) && writePrivateFile(path, data, error);
}

std::optional<QByteArray> readPrivate(const QString &path, QString *error)
{
    QString why;
    // On Windows another program that replaces it, or has it open for a moment, can keep it from
    // us.
    for (int attempt = 0; attempt < 10; ++attempt) {
        if (attempt > 0)
            QThread::msleep(20);
        QFile file;
        const bool isThere = QFile::exists(path);
        if (openSecret(file, path, &why))
            return file.readAll();
        if (!isThere)
            break;
    }
    *error = why;
    return std::nullopt;
}

} // namespace highraven
