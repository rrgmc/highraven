#include "platform/core/FileLinks_posix.h"

#include <QFile>
#include <QFileInfo>

#include <cerrno>

#include <sys/stat.h>
#include <unistd.h>

namespace highraven
{

namespace
{

// Up to the last slash, as the system reads it: "folder/.." is elsewhere when the folder is a link.
QString folderOf(const QString &path)
{
    const qsizetype slash = path.lastIndexOf(u'/');
    return slash < 0 ? QStringLiteral("./") : path.first(slash + 1);
}

// The owner of its folder can do anything there, so a link of theirs adds nothing.
bool isAnothers(const struct stat &link, const QString &path)
{
    if (link.st_uid == ::geteuid() || link.st_uid == 0)
        return false;
    struct stat folder = {};
    return ::stat(QFile::encodeName(folderOf(path)).constData(), &folder) != 0 ||
           folder.st_uid != link.st_uid;
}

} // namespace

bool followLinks(QString *path, QString *error)
{
    constexpr int kMost = 40; // as many as Linux follows
    QString at = *path;
    QString why = qt_error_string(ELOOP);
    for (int links = 0; links < kMost; ++links) {
        struct stat info = {};
        if (::lstat(QFile::encodeName(at).constData(), &info) != 0 || !S_ISLNK(info.st_mode)) {
            *path = at;
            return true;
        }
        if (isAnothers(info, at)) {
            why = QStringLiteral("another user of this computer made this link");
            break;
        }
        const QString target = QFileInfo(at).readSymLink();
        at = target.startsWith(u'/') ? target : folderOf(at) + target;
    }
    if (error)
        *error = QStringLiteral("%1: %2").arg(*path, why);
    return false;
}

} // namespace highraven
