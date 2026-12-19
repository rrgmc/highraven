#include "platform/core/InstanceLock.h"

#include "platform/core/PrivateFiles.h"

namespace highraven
{

InstanceLock::InstanceLock(const AppPaths &paths, App app)
    : m_folder(paths.dataFolder(app)), m_file(paths.lockFile(app))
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
    return takeFile();
}

} // namespace highraven
