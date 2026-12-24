#pragma once

#include "web/WebProfiles.h"

#include <QList>
#include <QObject>
#include <QTimer>

namespace highraven
{

class CollectorData;
class PageTabs;
class SessionPage;
struct Session;

// The pages of sessions in tabs of the main window, one for each session, which
// CollectorData::pageWanted() asks for (docs/design.md, "The page in a tab"). Only the ones looked
// at last are loaded, and none for long while the window is out of sight. Nothing of Qt WebEngine
// starts before the first one.
class SessionPages : public QObject
{
    Q_OBJECT

public:
    // Must be gone before the tabs are.
    SessionPages(const AppPaths &paths, CollectorData &data, PageTabs &tabs,
                 QObject *parent = nullptr);
    ~SessionPages() override;

    // Opens the session's tab, or goes to the one that it has. Null when the session has no page,
    // or its web folder cannot be used.
    SessionPage *open(const Session &session);

private:
    void loadCurrent();
    void unloadMost();
    void forget(SessionPage *page);
    void look(); // starts or stops the time after which all are unloaded

    CollectorData &m_data;
    PageTabs &m_tabs;
    WebProfiles m_profiles;
    QList<SessionPage *> m_pages;  // also those whose tab is closed, until they are deleted
    QList<SessionPage *> m_loaded; // the one looked at last comes first
    QTimer m_unloadAll;
};

} // namespace highraven
