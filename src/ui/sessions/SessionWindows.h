#pragma once

#include "ui/data/CollectorData.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <chrono>
#include <functional>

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

    // Selects the session in a list, for a click on a notification. False when none has it.
    using SelectInList = std::function<bool(const QString &session)>;
    // `wait` is how long a click can wait for the sessions: it may have started the program.
    void setSelectInList(SelectInList select,
                         std::chrono::milliseconds wait = std::chrono::seconds(5));
    // Goes to the session in a list, or opens its window when there is none that has it.
    void show(const QString &session);

    // What the menu bar of every window has on macOS: Quit and About.
    void setAppActions(const QList<QAction *> &actions) { m_appActions = actions; }

private:
    void showNow();

    CollectorData &m_data;
    SelectInList m_selectInList;
    QString m_wanted; // until the sessions are there
    QTimer m_wait;
    QHash<QString, QPointer<SessionDetails>> m_windows;
    QList<QAction *> m_appActions;
};

} // namespace highraven
