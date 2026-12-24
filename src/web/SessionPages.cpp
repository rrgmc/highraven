#include "web/SessionPages.h"

#include "platform/gui/Desktop.h"
#include "ui/data/CollectorData.h"
#include "web/SessionPage.h"

#include <utility>

namespace highraven
{

SessionPages::SessionPages(const AppPaths &paths, CollectorData &data, QObject *parent)
    : QObject(parent), m_data(data), m_profiles(paths)
{
    data.setShowsPages(true);
    connect(&data, &CollectorData::pageWanted, this, &SessionPages::open);
}

SessionPages::~SessionPages()
{
    // Before the profiles, which must outlive their pages.
    for (const QPointer<SessionPage> &window : std::as_const(m_windows))
        delete window;
}

SessionPage *SessionPages::open(const Session &session)
{
    if (const QPointer<SessionPage> window = m_windows.value(session.id)) {
        desktop::showInFront(window);
        return window;
    }
    if (session.open.web.isEmpty())
        return nullptr;
    QString error;
    QWebEngineProfile *profile = m_profiles.profile(session.agent, session.accountId, &error);
    if (!profile) {
        emit m_data.commandFailed(error);
        return nullptr;
    }
    auto *window = new SessionPage(profile, QUrl(session.open.web, QUrl::StrictMode),
                                   session.title, session.account, m_appActions);
    window->setAttribute(Qt::WA_DeleteOnClose);
    // Closing the main window ends the program, whatever else is open.
    window->setAttribute(Qt::WA_QuitOnClose, false);
    m_windows.insert(session.id, window);
    connect(window, &QObject::destroyed, this, [this, id = session.id] {
        if (const auto found = m_windows.constFind(id); found != m_windows.cend() && !*found)
            m_windows.erase(found);
    });
    // While the app is hidden, its window would have no menu bar and no icon in the Dock.
    desktop::setInDock(true);
    desktop::showInFront(window);
    return window;
}

} // namespace highraven
