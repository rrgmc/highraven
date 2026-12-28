#include "web/SessionPages.h"

#include "ui/dashboard/PageTabs.h"
#include "ui/data/CollectorData.h"
#include "ui/style/Icons.h"
#include "web/SessionPage.h"

#include <utility>

namespace highraven
{

SessionPages::SessionPages(const AppPaths &paths, CollectorData &data, PageTabs &tabs,
                           QObject *parent)
    : QObject(parent), m_data(data), m_tabs(tabs), m_profiles(paths)
{
    data.setShowsPages(true);
    connect(&data, &CollectorData::pageWanted, this, &SessionPages::open);
    connect(&tabs, &PageTabs::currentChanged, this, &SessionPages::look);
    connect(&tabs, &PageTabs::inSightChanged, this, &SessionPages::look);
    connect(&tabs, &PageTabs::limitsChanged, this, [this] {
        unloadMost();
        m_unloadAll.stop(); // the time may be another one
        look();
    });
    m_unloadAll.setSingleShot(true);
    connect(&m_unloadAll, &QTimer::timeout, this, [this] {
        const QList<SessionPage *> loaded = std::exchange(m_loaded, {});
        for (SessionPage *page : loaded)
            page->unload();
    });
    look();
}

SessionPages::~SessionPages()
{
    m_tabs.disconnect(this);
    const QStringList ids = m_tabs.ids();
    for (const QString &id : ids)
        m_tabs.close(id);
    // Before the profiles, which must outlive their pages.
    qDeleteAll(std::exchange(m_pages, {}));
}

SessionPage *SessionPages::open(const Session &session)
{
    if (m_tabs.show(session.id))
        return qobject_cast<SessionPage *>(m_tabs.page(session.id));
    if (session.open.web.isEmpty())
        return nullptr;
    QString error;
    QWebEngineProfile *profile = m_profiles.profile(session.agent, session.accountId, &error);
    if (!profile) {
        emit m_data.commandFailed(error);
        return nullptr;
    }
    auto *page = new SessionPage(profile, QUrl(session.open.web, QUrl::StrictMode), session.title,
                                 icons::icon(icons::forAgent(session.agent)), session.account);
    m_pages << page;
    connect(page, &QObject::destroyed, this, [this, page] { forget(page); });
    m_tabs.open(session.id, page);
    return page;
}

// While the window is out of sight, a page waits until it comes back.
void SessionPages::loadCurrent()
{
    auto *page = qobject_cast<SessionPage *>(m_tabs.page(m_tabs.current()));
    if (!page || !m_tabs.isInSight())
        return;
    page->load();
    m_loaded.removeAll(page);
    m_loaded.prepend(page);
    unloadMost();
}

void SessionPages::unloadMost()
{
    while (m_loaded.size() > m_tabs.limits().loaded)
        m_loaded.takeLast()->unload();
}

void SessionPages::forget(SessionPage *page)
{
    m_pages.removeAll(page);
    m_loaded.removeAll(page);
}

void SessionPages::look()
{
    if (m_tabs.isInSight() && !m_tabs.current().isEmpty()) {
        m_unloadAll.stop();
        loadCurrent();
    } else if (m_tabs.limits().unloadAfter.count() > 0 && !m_unloadAll.isActive()) {
        // From one dashboard to the next it goes on: no page was seen meanwhile.
        m_unloadAll.start(m_tabs.limits().unloadAfter);
    }
}

} // namespace highraven
