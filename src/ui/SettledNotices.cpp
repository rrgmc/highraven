#include "ui/SettledNotices.h"

#include "notices/Notices.h"
#include "ui/data/CollectorChoice.h"
#include "ui/data/CollectorData.h"

namespace highraven
{

SettledNotices::SettledNotices(const CollectorData &data, Notices &notices,
                               std::chrono::milliseconds rest, QObject *parent)
    : QObject(parent), m_data(data), m_notices(notices)
{
    m_look.setSingleShot(true);
    m_look.setInterval(rest);
    connect(&m_look, &QTimer::timeout, this, &SettledNotices::look);
    connect(&data, &CollectorData::reloaded, this, &SettledNotices::lookSoon);
    connect(&data, &CollectorData::sessionsChanged, this, &SettledNotices::lookSoon);
    // The answer can have come while it was decided which computer shows the notice.
    connect(&notices, &Notices::presented, this, &SettledNotices::lookSoon);
    connect(&data, &CollectorData::sessionOpened, this, [this](const QString &session) {
        const auto collector = m_data.choice().current();
        m_notices.opened(collector ? collector->id : QString(), session);
    });
}

void SettledNotices::lookSoon()
{
    if (!m_look.isActive() && m_notices.mayShowAny())
        m_look.start();
}

void SettledNotices::look()
{
    const auto collector = m_data.choice().current();
    if (!collector || !m_data.isLive())
        return; // it tells when all is loaded again
    m_notices.settle(collector->id, [this](const QString &id) -> const Session * {
        const SessionPointer known = m_data.find(id); // which its copy keeps
        return known && !known->session.archived ? &known->session : nullptr;
    });
}

} // namespace highraven
