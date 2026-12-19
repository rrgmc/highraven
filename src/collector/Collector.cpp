#include "collector/Collector.h"

namespace highraven
{

Collector::Collector(const AppPaths &paths, QObject *parent)
    : QObject(parent), m_lock(paths, App::Collector)
{
}

InstanceLock::Result Collector::start()
{
    return m_lock.take();
}

} // namespace highraven
