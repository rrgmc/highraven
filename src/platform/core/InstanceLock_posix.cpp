#include "platform/core/InstanceLock.h"

#include <QFile>

#include <cerrno>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace highraven
{

InstanceLock::Result InstanceLock::takeFile()
{
    // Closed in the programs we start: one that outlives us would keep the lock.
    const int file =
        ::open(QFile::encodeName(m_file).constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (file < 0) {
        m_error = QStringLiteral("%1: %2").arg(m_file, qt_error_string(errno));
        return Result::Failed;
    }
    int result = 0;
    do {
        result = ::flock(file, LOCK_EX | LOCK_NB);
    } while (result != 0 && errno == EINTR);
    if (result == 0) {
        m_handle = file;
        return Result::Taken;
    }
    const int code = errno;
    ::close(file);
    if (code == EWOULDBLOCK)
        return Result::AlreadyRunning;
    m_error = QStringLiteral("%1: %2").arg(m_file, qt_error_string(code));
    return Result::Failed;
}

void InstanceLock::release()
{
    if (m_handle != -1)
        ::close(static_cast<int>(m_handle));
    m_handle = -1;
}

} // namespace highraven
