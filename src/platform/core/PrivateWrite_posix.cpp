#include "platform/core/PrivateWrite.h"

#include "platform/core/AccessList_posix.h"
#include "platform/core/FileLinks_posix.h"

#include <QFile>
#include <QTemporaryFile>

#include <cerrno>
#include <cstdio>

#include <unistd.h>

namespace highraven
{

// Not QSaveFile: that one makes its file readable by all for a moment, and who opened it then can
// read what comes later.
bool writePrivateFile(const QString &path, const QByteArray &data, QString *error)
{
    QString target = path;
    if (!followLinks(&target, error))
        return false;
    QTemporaryFile file(target + QStringLiteral(".XXXXXX")); // has mode 600 from the start
    QString reason;
    if (!file.open() || file.write(data) != data.size() || !file.flush())
        reason = file.errorString();
    else if (!closeAccessList(file.handle()) || ::fsync(file.handle()) != 0 ||
             std::rename(QFile::encodeName(file.fileName()).constData(),
                         QFile::encodeName(target).constData()) != 0)
        reason = qt_error_string(errno);
    else {
        file.setAutoRemove(false);
        return true;
    }
    if (error)
        *error = QStringLiteral("%1: %2").arg(path, reason);
    return false;
}

} // namespace highraven
