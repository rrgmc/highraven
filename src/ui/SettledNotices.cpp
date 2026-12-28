#include "ui/SettledNotices.h"

#include "notices/Notices.h"
#include "ui/data/CollectorChoice.h"
#include "ui/data/CollectorData.h"
#include "ui/sessions/OpenPlan.h"
#include "ui/sessions/SessionCommands.h"

namespace highraven
{

SettledNotices::SettledNotices(CollectorData &data, Notices &notices,
                               std::chrono::milliseconds rest, QObject *parent)
    : QObject(parent), m_data(data), m_notices(notices)
{
    m_look.setSingleShot(true);
    m_look.setInterval(rest);
    connect(&m_look, &QTimer::timeout, this, &SettledNotices::look);
    connect(&data, &CollectorData::reloaded, this, &SettledNotices::lookSoon);
    connect(&data, &CollectorData::sessionsChanged, this, &SettledNotices::lookSoon);
    // After the session that a notice is about, which may have waited for this.
    connect(&data, &CollectorData::upToNoticeChanged, this, &SettledNotices::lookSoon);
    // The answer can have come while it was decided which computer shows the notice.
    connect(&notices, &Notices::presented, this, &SettledNotices::lookSoon);
    connect(&data, &CollectorData::sessionOpened, this, [this](const QString &session) {
        const auto collector = m_data.choice().current();
        m_notices.opened(collector ? collector->id : QString(), session);
    });
    // As the button in the details does. Without the session, or a link, the click still goes to
    // it.
    notices.setAction([this](const QString &id) -> NoticeAction {
        const SessionPointer known = m_data.find(id);
        if (!known)
            return {};
        const Session &session = known->session;
        return {.text = SessionCommands::openShortText(session),
                .link = SessionCommands::openPlan(m_data, session).link};
    });
    connect(&notices, &Notices::acted, this, [this](const QString &session, const QString &link) {
        SessionCommands::openLink(m_data, session, link);
    });
}

SettledNotices::~SettledNotices()
{
    m_notices.setAction(nullptr);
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
    const auto find = [this](const QString &id) -> const Session * {
        const SessionPointer known = m_data.find(id); // which its copy keeps
        return known && !known->session.archived ? &known->session : nullptr;
    };
    m_notices.settle(collector->id, m_data.upToNotice(), find);
}

} // namespace highraven
