#include "reporter/Reporter.h"

namespace highraven
{

Reporter::Reporter(const AppPaths &paths, HandOverSink *sink, QObject *parent)
    : QObject(parent), m_paths(paths), m_sink(sink), m_lock(paths, App::Reporter)
{
}

InstanceLock::Result Reporter::start()
{
    const InstanceLock::Result result = m_lock.take();
    m_error = m_lock.errorString();
    if (result != InstanceLock::Result::Taken || !m_sink)
        return result;
    m_intake = std::make_unique<Intake>(m_paths, *m_sink,
                                        Intake::Options{.port = m_paths.ports().reporter});
    if (!m_intake->start(&m_error)) {
        m_intake.reset();
        m_lock.release();
        return InstanceLock::Result::Failed;
    }
    return result;
}

} // namespace highraven
