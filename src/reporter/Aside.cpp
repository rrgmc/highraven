#include "reporter/Aside.h"

#include <QCoreApplication>

namespace highraven
{

namespace
{

constexpr int kThreads = 8;
constexpr int kEndMs = 2000;

} // namespace

Aside::Aside() : m_relay(std::make_shared<Relay>()), m_pool(new QThreadPool)
{
    m_pool->setMaxThreadCount(kThreads);
}

Aside::~Aside()
{
    {
        const QMutexLocker locker(&m_relay->mutex);
        m_relay->closed = true;
    }
    QCoreApplication::removePostedEvents(&m_relay->object);
    m_pool->clear();
    // The pool's own end would wait for as long as it takes. The process ends anyway.
    if (m_pool->waitForDone(kEndMs))
        delete m_pool;
}

} // namespace highraven
