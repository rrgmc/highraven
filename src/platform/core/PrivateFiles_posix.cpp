#include "platform/core/PrivateFiles.h"

#include "platform/core/AccessList_posix.h"
#include "platform/core/FileLinks_posix.h"

#include <QFile>
#include <QFileInfo>

#include <cerrno>
#include <utility>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace highraven
{

namespace
{

// What is looked at is what is changed and used: a path can lead elsewhere a moment later.
class OpenFile
{
public:
    explicit OpenFile(int file) : m_file(file) {}
    ~OpenFile()
    {
        if (m_file >= 0)
            ::close(m_file);
    }
    OpenFile(const OpenFile &) = delete;
    OpenFile &operator=(const OpenFile &) = delete;

    explicit operator bool() const { return m_file >= 0; }
    int get() const { return m_file; }
    int release() { return std::exchange(m_file, -1); }

private:
    int m_file;
};

bool failed(const QString &path, QString *error)
{
    if (error)
        *error = QStringLiteral("%1: %2").arg(path, qt_error_string(errno));
    return false;
}

bool refused(const QString &path, const char *why, QString *error)
{
    if (error)
        *error = QStringLiteral("%1: %2").arg(path, QLatin1StringView(why));
    return false;
}

// Never waits, as a pipe would let it.
int openAt(const QString &path, int flags)
{
    const QByteArray name = QFile::encodeName(path);
    return ::open(name.constData(), flags | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
}

// The same through a link at the end of the path, if it is one to follow. One that comes after the
// look at it is not followed.
int openThrough(const QString &path, int flags, QString *error)
{
    QString target = path;
    if (!followLinks(&target, error))
        return -1;
    const int file = openAt(target, flags);
    if (file < 0)
        failed(path, error);
    return file;
}

// The user's own, with a mode that keeps all others out.
bool isClosed(const struct stat &info)
{
    return info.st_uid == ::geteuid() && (info.st_mode & (S_IRWXG | S_IRWXO)) == 0;
}

bool makePrivate(const OpenFile &file)
{
    struct stat info = {};
    return ::fstat(file.get(), &info) == 0 &&
           ::fchmod(file.get(), S_ISDIR(info.st_mode) ? 0700 : 0600) == 0 &&
           closeAccessList(file.get());
}

} // namespace

bool ensurePrivateFolder(const QString &path, QString *error)
{
    if (!QFileInfo::exists(path)) {
        const QString parent = QFileInfo(path).absolutePath();
        if (parent != path && !QFileInfo::exists(parent) && !ensurePrivateFolder(parent, error))
            return false;
        // Made private at once, never open for a moment. Another program may make it meanwhile.
        if (::mkdir(QFile::encodeName(path).constData(), 0700) != 0 && errno != EEXIST)
            return failed(path, error);
    }
    const OpenFile folder(openThrough(path, O_RDONLY | O_DIRECTORY, error));
    return folder && (makePrivate(folder) || failed(path, error));
}

bool makePrivate(const QString &path, QString *error)
{
    const OpenFile file(openThrough(path, O_RDONLY, error));
    return file && (makePrivate(file) || failed(path, error));
}

bool isPrivate(const QString &path)
{
    const QByteArray name = QFile::encodeName(path);
    struct stat info = {};
    return ::stat(name.constData(), &info) == 0 && isClosed(info) &&
           !accessListOpens(name.constData());
}

bool claimRestored(const QString &path, QString *error)
{
    struct stat info = {};
    return ::stat(QFile::encodeName(path).constData(), &info) == 0 && isClosed(info) &&
           makePrivate(path, error);
}

bool openPrivate(QFile &file, const QString &path, QIODevice::OpenMode mode, QString *error)
{
    OpenFile opened(openThrough(
        path, O_RDWR | O_CREAT | (mode.testFlag(QIODevice::Append) ? O_APPEND : 0), error));
    if (!opened)
        return false;
    if (!makePrivate(opened))
        return failed(path, error);
    if (!file.open(opened.get(), mode | QIODevice::ReadWrite, QFile::AutoCloseHandle))
        return refused(path, qPrintable(file.errorString()), error);
    opened.release();
    return true;
}

bool openSecret(QFile &file, const QString &path, QString *error)
{
    if (!mayHoldSecret(path, error))
        return false;
    OpenFile opened(openAt(path, O_RDONLY));
    struct stat info = {};
    if (!opened || ::fstat(opened.get(), &info) != 0)
        return failed(path, error);
    if (!S_ISREG(info.st_mode) || !isClosed(info))
        return refused(path, "other users can open it, so it is not used", error);
    if (!closeAccessList(opened.get()))
        return failed(path, error);
    if (!file.open(opened.get(), QIODevice::ReadOnly, QFile::AutoCloseHandle))
        return refused(path, qPrintable(file.errorString()), error);
    opened.release();
    return true;
}

bool mayHoldSecret(const QString &path, QString *error)
{
    struct stat info = {};
    if (::lstat(QFile::encodeName(path).constData(), &info) != 0 || !S_ISLNK(info.st_mode))
        return true;
    return refused(path, "it is a link, so it is not used: put the file itself there", error);
}

} // namespace highraven
