#pragma once

#include "collector/StepTimes.h"
#include "protocol/Activity.h"
#include "protocol/Hours.h"
#include "protocol/Rules.h"
#include "protocol/Session.h"

#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QStringList>

#include <algorithm>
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
        StatusThen asOf; // for a filter
        bool isInferred = false;
        std::optional<SessionState> from;
        bool isMyPrompt = false; // a prompt of mine changed the state
        QString summary;
        SummarySource summarySource = SummarySource::None;
        QString detail;
        int subagents = 0;
        QString waitPr;
        bool background = false;
        QString question;               // of a need, or of a notice, which the board adds
        QString reason;                 // of both too
        std::optional<Failure> failure; // the same
        QString tool;                   // of a need
        QStringList steps;              // those that it finished
        QString pull;                   // the URL of one that it linked
        QString repo;                   // of the tag
        QString tag;
        WorkStatus status; // of a notice
    };

    // How the session was at some moment.
    struct Moment {
        SessionState state;
        StatusThen status;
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
    // Whether `event`, the next one, only says again what an earlier one of its turn said: it
    // changes nothing (docs/protocol.md, "Repeats").
    bool isRepeat(const Event &event) const;
    // Applies what comes from the clock alone, up to `now`: possibly stuck, a tool that is silent
    // for too long, and the end of a wait on CI at its limit. True when something changed. Without
    // it the session is as of its last event.
    bool advance(Time now, const Rules &rules);
    // Forgets what happened before `cut`, as the log does.
    void trim(Time cut);

    // As of the last advance(). What the collector alone knows (the archive, the category, stale,
    // the times) is not filled in.
    const Session &session() const { return m_session; }
    // The event that put the session in its state, or after which it was silent for too long; empty
    // when the clock or a wait's end did.
    const QString &stateEventId() const { return m_stateEventId; }
    // The event that asked what the session needs me for now, or that it failed with. A second
    // question in the same state has another one, where stateEventId() is still the first.
    const QString &askEventId() const { return m_askEventId; }
    // When that event was, by the clock of the session's computer.
    Time askedAt() const { return m_askedAt; }
    // When the newest event was, of any kind: also a summary, which is no sign of life.
    Time newestEventAt() const { return m_last.time; }
    // When a tool that is silent now counts as waiting for me; kNoTime for never.
    Time nextGuess() const;
    // The details among them too (protocol/Activity.h).
    const std::vector<Entry> &entries() const { return m_entries; }

    // That the last turn finished: nothing of what it was asked goes on or waits for me. Not one
    // that only gave a summary or the progress, nor one that I broke off.
    struct Finish {
        Time at{};
        QString eventId; // the same on every collector that has the same events
    };
    // As long as it stays so.
    std::optional<Finish> finish() const;
    // The first one from after `known` that stayed so for `held` before another turn began. Only
    // the latest ones are kept.
    std::optional<Finish> pastFinish(Time known, std::chrono::milliseconds held) const;

    // What is news to me (docs/collector.md, "Seen and unseen"), by the clock of the session's
    // computer. That it needs me is some only while it waits. That a turn failed, or finished as
    // finish() says, stays so when the agent goes on by itself.

    // The oldest from after both `seen` and what I last did in the session, as of `now`. A finished
    // turn is news once nothing went on for `held`. Each is news for `limit`, or until it is seen
    // with a limit of 0. kNoTime for none.
    Time newsSince(Time seen, Time now, std::chrono::milliseconds held,
                   std::chrono::milliseconds limit) const;
    // When that changes next by the clock alone, should nothing go on: the turn that finished last
    // becomes news, or the limit of some is over. kNoTime when nothing will.
    Time nextNews(Time seen, Time now, std::chrono::milliseconds held,
                  std::chrono::milliseconds limit) const;
    // How far the session has come: what it has said or done, or the clock made of it.
    Time cameUntil() const { return std::max(m_session.lastEventAt, m_session.stateSince); }

    // Within [from, to), where `to` is at most the time of the last advance().
    WorkTimes timesIn(Time from, Time to) const;
    // Of the same, in seconds, what `count` counts: working time, without the background when it
    // says so, and each wait for my answer up to its longest, when it says so.
    qint64 countedIn(Time from, Time to, const HoursCount &count) const;
    // How long it rested since its list of tasks began, as of the last advance(). Nothing without a
    // list whose beginning is known. What the log forgot counts as work.
    TasksRest tasksRest() const;
    // Those of its lists of tasks that are over, as far back as the log goes.
    const std::vector<PastStep> &pastSteps() const { return m_pastSteps; }
    // Where the session can have spent time, up to `now`, oldest first: from the beginning of each
    // state to its end, but no longer than `quiet` after its last event.
    struct Span {
        Time from;
        Time to;
    };
    std::vector<Span> activeSpans(Time now, std::chrono::milliseconds quiet) const;
    // Just before `time`. Nothing when the session had not started, or the log forgot.
    std::optional<Moment> momentBefore(Time time) const;
    // The first moment that is still known; kNoTime when there is none.
    Time firstKnown() const;

private:
    // Background is working while only subagents or its own tasks run.
    enum class Spent { Nowhere, Working, Background, Waiting, Idle };

    // A stretch of time in which nothing here changes. It lasts until the next one.
    struct Stretch {
        Time from;
        Time lastEvent; // the last one in it, or before it
        SessionState state;
        StatusThen status;
        bool stuck;
        Spent spent;
    };

    struct Subagent {
        SubagentRun run;
        Time lastAt;
    };

    // A tool that began and was not heard of since.
    struct Call {
        QString eventId;
        QString nativeEvent;
        QString tool;
        Time at;
        Time worryAt;
    };

    Entry &add(Time time, ActivityKind kind);
    void addStateEntry(Time time, SessionState from);
    void addNeed(Time time);
    // What is new in the session since it was like this.
    struct Before {
        QList<PullLink> pulls;
        QList<TagLink> tags;
        QList<Task> tasks;
        Time compactedAt;
    };
    Before before() const;
    void addNews(const Event &event, const Before &before);
    void mark(Time time);
    Spent spent() const;
    Rules::Duration stuckLimit(const Rules &rules) const;
    // Whether there is more than a wait on CI.
    bool worksInBackground() const { return m_session.subagents > 0 || m_session.background; }
    void describe(const Event &event);
    void link(const Event &event);
    void follow(const Event &event, const Rules &rules); // the subagents
    void open(const Event &event, Time startedAt);
    void count(int running, Time time);
    void listSubagents();
    void addDetails(const Event &event);
    void watch(const Event &event, const Rules &rules); // the silent tools
    void noteSteps(bool isNewList, Time time); // once the list of tasks has changed
    void rememberTurn(const Event &event);
    void followTurn(const Event &event); // to its finish, once the state is that after the event
    struct PastFinish {
        Finish finish;
        Time until; // when the next turn began
    };
    void nothingGoesOn(Time time, const QString &eventId);
    // Remembers the question that is open when a turn for a report begins, and forgets it once
    // something else than that turn goes on. Before the event changes the state.
    void holdQuestion(const Event &event);
    // Whether the turn for a report ended with that question again.
    bool asksTheSame(const Event &event) const;
    // Whether that turn ended without a word of the question, which it did not answer.
    bool leavesItOpen(const Event &event) const;
    // What the event says that I did, once the state is that after it. `before` is the state
    // before, `needs` what the session needed me for then.
    void noteMyPart(const Event &event, SessionState before, bool wasGuessed,
                    const std::optional<Needs> &needs, Time askedAt);
    void guessAWait(Time time);
    void dueQuestion(Time time); // the open question has waited for long enough
    // Only tasks of its own go on, and were silent for long enough: such as a server, which never
    // ends.
    bool isOnlyOwnTasks() const
    {
        return m_session.state == SessionState::Background && m_session.background &&
               m_session.subagents == 0 && !m_session.asksMeanwhile();
    }
    void quietTasks(Time time);
    void resume(const ResumedReports &reports, Time at);
    void act(const Event &event, const Rules &rules);
    void endCiWait(Time time, const QString &reason);

    Session m_session;
    bool m_asked = false;
    QString m_stateEventId;
    QString m_askEventId;
    Time m_askedAt{};
    QHash<QString, Subagent> m_subagents; // the running ones
    QList<SubagentRun> m_endedSubagents;  // of the last minutes, the newest last
    // Details of subagents whose start did not come yet: they overlap.
    QHash<QString, SubagentRun> m_earlyDetails;
    // Running ones that the agent counts at a turn's end, and whose start was not seen here.
    int m_unseenSubagents = 0;
    Time m_unseenAt{}; // when it counted them
    // By subagent, with an empty ID for the session's own agent: one tool each, the last.
    QMap<QString, Call> m_calls;
    // The question that a turn for a report interrupted: when that turn asks it again, or asks
    // nothing, the same wait goes on (docs/collector.md, "Notifications").
    struct HeldQuestion {
        SessionState state; // NeedsInput, or Background for one that can wait
        Time since;
        QString stateEventId;
        QString askEventId;
        Time askedAt;
        Needs needs;
        EventOrigin origin;
        Confidence confidence;
    };
    std::optional<HeldQuestion> m_held;
    std::optional<SessionState> m_guessedFrom; // the state that a guessed wait took the place of
    QString m_turn;                            // the ID of the latest turn, when the agent has one
    bool m_turnEnded = false;
    QStringList m_pastTurns;   // that ended before another one began; the newest last
    QString m_lastSaid;        // the turn's end or the question that nothing came after
    bool m_turnGoesOn = false; // or waits for me, or for what it left in the background
    // What goes on finishes no turn: only a report, or what a turn left that I broke off.
    bool m_isUncounted = false;
    Finish m_finish; // of the last turn, unless another one goes on; not set for none
    QList<PastFinish> m_pastFinishes; // of the turns before, the newest last
    // A failed or finished turn from after I last did something in the session.
    struct News {
        Time at;
        std::optional<Time> until; // when another turn began after one that finished
    };
    QList<News> m_news; // the newest last, without m_finish
    // Calls `visit(at, shownFrom)` for all that newsSince() can count: when it was, and from when
    // it is news.
    template <typename Visit>
    void visitNews(Time seen, std::chrono::milliseconds held, const Visit &visit) const;
    // What was until then, I have seen: I prompted the session, answered it or broke it off.
    Time m_actedAt{};
    Event m_last;          // only what isNext() compares
    Time m_derivedUntil{}; // the last change that advance() made
    std::vector<Entry> m_entries;
    quint32 m_nextNumber = 0;
    std::vector<Stretch> m_stretches;
    // Each step of the list that goes on, from the beginning of the list. Empty when the log forgot
    // that, as half a list says nothing of a whole one.
    struct StepStart {
        int done;
        int left;
        qint64 before; // how long the session had worked on the list, in seconds
    };
    std::vector<StepStart> m_steps;
    std::vector<PastStep> m_pastSteps;
};

} // namespace highraven
