#include "platform/core/InstanceLock.h"

#include "platform/core/PrivateFiles.h"

#include <QFile>
#include <QThread>

namespace highraven
{

namespace
{

// A hook looks whether Watcher runs by trying its lock, and holds it for some microseconds then
// (hook/HookSystem.h). So a lock that is taken is tried again for a moment.
constexpr int kTries = 10;
constexpr unsigned long kPauseMs = 5;

} // namespace

InstanceLock::InstanceLock(const AppPaths &paths, App app)
    : m_folder(paths.dataFolder(app)), m_file(paths.lockFile(app))
{
}

InstanceLock::InstanceLock(const QString &folder)
    : m_folder(folder), m_file(folder + QStringLiteral("/instance.lock"))
{
}

InstanceLock::~InstanceLock()
{
    release();
}

InstanceLock::Result InstanceLock::take()
{
    if (m_handle != -1)
        return Result::Taken;
    m_error.clear();
    if (!ensurePrivateFolder(m_folder, &m_error))
        return Result::Failed;
    Result result = takeFile();
    for (int tries = 1; result == Result::AlreadyRunning && tries < kTries; ++tries) {
        QThread::msleep(kPauseMs);
        result = takeFile();
    }
    return result;
}

bool InstanceLock::isTaken(const AppPaths &paths, App app)
{
    InstanceLock lock(paths, app);
    return QFile::exists(lock.m_file) && lock.takeFile() == Result::AlreadyRunning;
}

} // namespace highraven
