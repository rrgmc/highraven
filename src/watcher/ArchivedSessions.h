#pragma once

#include "watcher/Aside.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>

#include <chrono>
#include <optional>

namespace highraven
{

class SessionCache;
class SessionQueues;

// Ends the sessions that I archive in their agent, where its hooks say nothing of that and a file
// of its own does (docs/watcher.md, "A session that was archived"). It looks only while there is a
// session of such an agent.
class ArchivedSessions : public QObject
{
    Q_OBJECT

public:
    struct Options {
        std::chrono::milliseconds pause{10000}; // between two looks
        std::chrono::milliseconds limit{2000};  // of one look, at all of them
    };

    // `cache` and `queues` must outlive it.
    ArchivedSessions(SessionCache &cache, SessionQueues &queues, const Options &options,
                     QObject *parent = nullptr);
    ~ArchivedSessions() override;

    // With the sessions that were there before a restart.
    void start();

private:
    // When each was archived, by the session's key.
    using Found = QHash<QString, QDateTime>;

    void follow(const QString &key);
    void look();
    void looked(const std::optional<Found> &found);

    SessionCache &m_cache;
    SessionQueues &m_queues;
    Options m_options;
    QTimer m_timer; // runs while there is something to look at, but not during a look
    bool m_looking = false;
    Aside m_aside; // ends first, so nothing comes back to a half-gone object
};

} // namespace highraven
