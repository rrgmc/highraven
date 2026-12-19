#include "reporter/Reporter.h"

namespace highraven
{

Reporter::Reporter(const AppPaths &paths, QObject *parent)
    : QObject(parent), m_lock(paths, App::Reporter)
{
}

InstanceLock::Result Reporter::start()
{
    return m_lock.take();
}

} // namespace highraven
