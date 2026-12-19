#include "reporter/FollowedCollector.h"

#include <algorithm>

namespace highraven
{

FollowedCollector::FollowedCollector(int count, Time now)
    : m_reachedAt(static_cast<std::size_t>(count)), m_noneSince(now)
{
}

void FollowedCollector::reached(int index, Time now)
{
    auto &at = m_reachedAt.at(static_cast<std::size_t>(index));
    if (!at)
        at = now;
}

void FollowedCollector::lost(int index, Time now)
{
    m_reachedAt.at(static_cast<std::size_t>(index)).reset();
    if (index == m_current) {
        m_current = -1;
        // The others are known already. With none left, whoever comes back first waits again.
        const bool hasOther = std::any_of(m_reachedAt.begin(), m_reachedAt.end(),
                                          [](const auto &at) { return at.has_value(); });
        m_noneSince = hasOther ? now - kGrace : now;
    }
}

int FollowedCollector::update(Time now)
{
    for (int i = 0; i < static_cast<int>(m_reachedAt.size()); ++i) {
        const auto &at = m_reachedAt[static_cast<std::size_t>(i)];
        if (!at)
            continue;
        if (i == m_current)
            break;
        if (m_current < 0) {
            if (i == 0 || now - m_noneSince >= kGrace)
                m_current = i;
            break;
        }
        if (now - *at >= kSteady) {
            m_current = i;
            break;
        }
    }
    return m_current;
}

bool FollowedCollector::isSettled() const
{
    const int best = m_current < 0 ? static_cast<int>(m_reachedAt.size()) : m_current;
    for (int i = 0; i < best; ++i) {
        if (m_reachedAt[static_cast<std::size_t>(i)])
            return false;
    }
    return true;
}

} // namespace highraven
