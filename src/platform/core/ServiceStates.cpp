#include "platform/core/ServiceStates.h"

namespace highraven
{

void ServiceStates::enter(State state, quint32 exitCode)
{
    const bool isPending = state == State::Starting || state == State::Stopping;
    m_now.state = state;
    m_now.takesStop = state == State::Running;
    m_now.exitCode = exitCode;
    m_now.checkPoint = isPending ? 1 : 0;
    m_now.wait = isPending ? kPatience : std::chrono::seconds(0);
    m_send(m_now);
}

void ServiceStates::starting()
{
    const std::lock_guard locker(m_mutex);
    if (!m_isOver)
        enter(State::Starting);
}

void ServiceStates::running()
{
    const std::lock_guard locker(m_mutex);
    if (!m_isOver && m_now.state == State::Starting)
        enter(State::Running);
}

bool ServiceStates::stopping()
{
    const std::lock_guard locker(m_mutex);
    if (m_isOver || m_now.state != State::Running)
        return false;
    enter(State::Stopping);
    return true;
}

void ServiceStates::stopped(quint32 exitCode)
{
    const std::lock_guard locker(m_mutex);
    if (m_isOver)
        return;
    m_isOver = true;
    enter(State::Stopped, exitCode);
}

void ServiceStates::beat()
{
    const std::lock_guard locker(m_mutex);
    if (m_isOver || m_now.checkPoint == 0)
        return;
    const auto longest = m_now.state == State::Starting ? kLongestStart : kLongestStop;
    if (m_now.checkPoint * kBeatEvery >= longest)
        return;
    ++m_now.checkPoint;
    m_send(m_now);
}

} // namespace highraven
