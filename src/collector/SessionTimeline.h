#pragma once

#include "collector/Rules.h"
#include "protocol/Activity.h"
#include "protocol/Session.h"

#include <QHash>
#include <QJsonObject>

#include <vector>

namespace highraven
{

// Everything that a session's events say about it: what it is now, what happened to it, and how it
// spent its time. It depends on the events and on the clock alone, never on the order in which the
// events arrived: a late one is put in its place by going through them all again (Board does that).
class SessionTimeline
{
public:
    // One entry of the feed. Activity adds the session to it.
    struct Entry {
        quint32 number; // within the session, for entries of the same time
        Time time;
        ActivityKind kind;
        SessionState state;
        std::optional<SessionState> from;
        QString summary;
        SummarySource summarySource = SummarySource::None;
        QString detail;
        int subagents = 0;
        QString waitPr;
    };

    // How the session was at some moment.
    struct Moment {
        SessionState state;
        bool stuck;
        Time lastEvent;
        bool isLatest; // nothing has changed since
    };

    SessionTimeline() = default;

    // What is left of the events that the log no longer has, and the timeline that goes on from it.
    QJsonObject toBase() const;
    static SessionTimeline fromBase(const QJsonObject &base);

    // Whether `event` comes after everything that is already here.
    bool isNext(const Event &event) const;
    // Adds the next event.
    void apply(const Event &event, const Rules &rules);
    // Applies what comes from the clock alone, up to `now`: possibly stuck, and the end of a wait
    // on CI at its limit. True when something changed. Without it the session is as of its last
    // event.
    bool advance(Time now, const Rules &rules);
    // Forgets what happened before `cut`, as the log does.
    void trim(Time cut);

    // As of the last advance(). What the collector alone knows (the archive, the category, stale,
    // the times) is not filled in.
    const Session &session() const { return m_session; }
    // The event that put the session in its state; empty when the clock or a wait's end did.
    const QString &stateEventId() const { return m_stateEventId; }
    const std::vector<Entry> &entries() const { return m_entries; }

    // Within [from, to), where `to` is at most the time of the last advance().
    WorkTimes timesIn(Time from, Time to) const;
    // Just before `time`. Nothing when the session had not started, or the log forgot.
    std::optional<Moment> momentBefore(Time time) const;
    // The first moment that is still known; kNoTime when there is none.
    Time firstKnown() const;

private:
    enum class Spent { Nowhere, Working, Waiting, Idle };

    // A stretch of time in which nothing here changes. It lasts until the next one.
    struct Stretch {
        Time from;
        Time lastEvent; // the last one in it, or before it
        SessionState state;
        bool stuck;
        Spent spent;
    };

    struct Subagent {
        QString type;
        Time startedAt;
        Time lastAt;
    };

    Entry &add(Time time, ActivityKind kind);
    void addStateEntry(Time time, SessionState from);
    void mark(Time time);
    Spent spent() const;
    Rules::Duration stuckLimit(const Rules &rules) const;
    void describe(const Event &event);
    void link(const Event &event);
    void follow(const Event &event, const Rules &rules); // the subagents
    void act(const Event &event, const Rules &rules);
    void endCiWait(Time time, const QString &reason);

    Session m_session;
    bool m_asked = false;
    QString m_stateEventId;
    QHash<QString, Subagent> m_subagents; // the running ones
    Event m_last;                         // only what isNext() compares
    Time m_derivedUntil{};                // the last change that advance() made
    std::vector<Entry> m_entries;
    quint32 m_nextNumber = 0;
    std::vector<Stretch> m_stretches;
};

} // namespace highraven
