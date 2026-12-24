#pragma once

#include "web/WebProfiles.h"

#include <QHash>
#include <QObject>
#include <QPointer>

class QAction;

namespace highraven
{

class CollectorData;
class SessionPage;
struct Session;

// The windows with the pages of sessions, one for each session, which CollectorData::pageWanted()
// asks for (docs/design.md, "The page in a window of High Raven"). Nothing of Qt WebEngine starts
// before the first one.
class SessionPages : public QObject
{
    Q_OBJECT

public:
    SessionPages(const AppPaths &paths, CollectorData &data, QObject *parent = nullptr);
    ~SessionPages() override;

    // Opens the session's window, or brings the one that it has to the front. Null when the session
    // has no page, or its web folder cannot be used.
    SessionPage *open(const Session &session);

    // What the menu bar of every window has on macOS: Quit and About.
    void setAppActions(const QList<QAction *> &actions) { m_appActions = actions; }

private:
    CollectorData &m_data;
    WebProfiles m_profiles;
    QHash<QString, QPointer<SessionPage>> m_windows;
    QList<QAction *> m_appActions;
};

} // namespace highraven
