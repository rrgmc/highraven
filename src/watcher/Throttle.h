#pragma once

#include "protocol/Event.h"

#include <QHash>
#include <QSet>
#include <QString>

#include <chrono>

namespace highraven
{

// A tool's end comes with every tool call. As the heartbeat of a working session one in a while is
// enough, so the rest are held back, except those that say more: the first after a state other than
// working, which ends a wait on me at once, and those with a pull request, with a change in the
// repositories or in the list of tasks, with a new title, or with reports that go on. So is the one
// after a tool's start that went out, since without it that start would look like a wait.
class Throttle
{
public:
    // 0 holds nothing back.
    explicit Throttle(std::chrono::milliseconds interval) : m_interval(interval) {}

    // From the next event on.
    void setInterval(std::chrono::milliseconds interval) { m_interval = interval; }

    // Whether to send an event. Every event that happens goes through here, in order.
    bool passes(const Event &event);
    // The session has ended.
    void forget(const QString &key) { m_beats.remove(key); }
    // Forgets the sessions with nothing for a day.
    void prune(Time now);

private:
    struct Beat {
        Time at{};             // of the last event that passed
        bool working = false;  // what it made of the session
        bool turnOver = false; // so the next sign of the session's own work is news
        // The subagent that asked me something, whose own events alone end the question.
        QString waitingSubagent;
        QSet<QString> calling; // who began a tool and has not been heard of since
        QString repositories;
    };

    std::chrono::milliseconds m_interval;
    QHash<QString, Beat> m_beats;
};

} // namespace highraven
