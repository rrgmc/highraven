#pragma once

#include "ui/data/CollectorData.h"

#include <QHash>
#include <QObject>
#include <QPointer>

class QAction;

namespace highraven
{

class SessionDetails;

// The details windows, one for each session (docs/design.md, "Session details").
class SessionWindows : public QObject
{
    Q_OBJECT

public:
    explicit SessionWindows(CollectorData &data, QObject *parent = nullptr);
    ~SessionWindows() override;

    // Opens the session's window, or brings the one it has to the front. It need not be a session
    // that the collector knows: then the window says so.
    SessionDetails *open(const QString &session);

    // What the menu bar of every window has on macOS: Quit and About.
    void setAppActions(const QList<QAction *> &actions) { m_appActions = actions; }

private:
    CollectorData &m_data;
    QHash<QString, QPointer<SessionDetails>> m_windows;
    QList<QAction *> m_appActions;
};

} // namespace highraven
