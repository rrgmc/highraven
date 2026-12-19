#include "platform/core/PrivateFiles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cerrno>

#include <sys/stat.h>
#include <unistd.h>

namespace highraven
{

namespace
{

bool failed(const QString &path, QString *error)
{
    if (error)
        *error = QStringLiteral("%1: %2").arg(path, qt_error_string(errno));
    return false;
}

} // namespace

bool ensurePrivateFolder(const QString &path, QString *error)
{
    if (!QFileInfo::exists(path)) {
        if (!QDir().mkpath(QFileInfo(path).absolutePath()))
            return failed(path, error);
        // Made private at once, never open for a moment. Another program may make it meanwhile.
        if (::mkdir(QFile::encodeName(path).constData(), 0700) != 0 && errno != EEXIST)
            return failed(path, error);
    }
    return makePrivate(path, error);
}

bool makePrivate(const QString &path, QString *error)
{
    const QByteArray name = QFile::encodeName(path);
    struct stat info = {};
    if (::stat(name.constData(), &info) != 0 ||
        ::chmod(name.constData(), S_ISDIR(info.st_mode) ? 0700 : 0600) != 0)
        return failed(path, error);
    return true;
}

bool isPrivate(const QString &path)
{
    struct stat info = {};
    return ::stat(QFile::encodeName(path).constData(), &info) == 0 && info.st_uid == ::geteuid() &&
           (info.st_mode & (S_IRWXG | S_IRWXO)) == 0;
}

} // namespace highraven
