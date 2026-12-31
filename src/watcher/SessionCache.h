#pragma once

#include "platform/core/ProcessIdentity.h"
#include "protocol/Capabilities.h"
#include "protocol/Progress.h"
#include "protocol/Session.h"
#include "protocol/Time.h"
#include "watcher/AgentEvent.h"
#include "watcher/CiWaits.h"
#include "watcher/FormatCheck.h"
#include "watcher/TaskList.h"
#include "watcher/Transcript.h"

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

class AppPaths;
struct AgentEvent;

// What is kept of one session on its machine. It holds prompts and a reply, so it is never sent,
// and its file is readable by its owner only.
struct CachedSession {
    struct Repository {
        QString folder;
        QDateTime touched;
        QDateTime changed{}; // edited or committed in; not valid when it only looked
        friend bool operator==(const Repository &, const Repository &) = default;
    };

    QString agent;        // "claude"
    QString id;           // the agent's own
    QString accountId;    // AccountIds.h; empty while not known
    QString accountPlace; // where that account is signed in, for people
    QString configFolder; // the agent's, or empty for its usual one
    QString folder;       // where the session last worked
    QDateTime lastEvent;
    // The last one recorded: an event can come again after a crash.
    QString lastEventId;
    Time newest{}; // when the newest of its events happened
    // What runs it, when its end is also the session's: that of the newest event.
    std::optional<ProcessIdentity> process;
    bool inTerminal = false; // as SessionProcess has it
    // Where it can be opened on this machine, which is still so once it has ended. Nothing when its
    // agent has no such links.
    std::optional<QString> localLink;

    QStringList prompts;    // the last ones, oldest first
    QString reply;          // the last one
    qint64 changes = 0;     // how often either changed
    bool changed = false;   // since the last summary
    QDateTime summaryTried; // automatic ones
    QDateTime summarySent;
    QDateTime summaryByHand;
    // The same for how far it is. It changed when there was a reply or another list of tasks, and
    // not when I only asked something: nothing is known yet of how far that is.
    bool progressChanged = false;
    QDateTime progressTried;
    QDateTime progressSent;
    QDateTime progressByHand;
    std::optional<Progress> progress; // the last one of either
    // One of our skills ran: its turn's reply is that report, unless a command sent a summary
    // first.
    Report reportAsked = Report::None;
    // The reports that come at an interval, from the prompt that set them up.
    struct Schedule {
        int everySeconds = 0;
        Time until{}; // or not set, for one that goes on
        // The interval of one that the agent took off its list, as while a question waits for me or
        // the work can only wait.
        // It counts again when the agent puts it back, which does not say how often.
        int pausedSeconds = 0;
        // Our mod sends them (docs/watcher.md, "The mod"). They go on with the next turn, and no
        // agent has them on a list.
        bool isOfMod = false;
        void pause();
        bool isKnown() const { return everySeconds > 0 || pausedSeconds > 0; }
        friend bool operator==(const Schedule &, const Schedule &) = default;
    };
    Schedule summarySchedule;
    Schedule progressSchedule;
    bool setsSchedule = false; // the turn that goes on set one up
    // How far its transcript was read for milestones, which it writes while progress reports come
    // at an interval, or are paused. -1 while there is no interval.
    qint64 milestonesReadTo = -1;
    bool reportTurn = false; // the turn of that prompt, whose reply is no work of the session
    QString reportTurnId;    // empty for an agent that names no turns
    QString turn;            // the last one that it named

    QString question;    // asked through a tool, for the turn's end
    QStringList options; // as AgentEvent has it, and so the next two
    int questions = 0;
    bool questionCanWait = false;
    bool offersArchive = false;
    // It was announced already, and waits for its answer while the session goes on.
    bool questionOpen = false;
    // The approvals that wait, with the ID of the call that each is about.
    struct Approval {
        QString subagentId;
        QString callId;
        friend bool operator==(const Approval &, const Approval &) = default;
    };
    QList<Approval> approvals;
    std::optional<Capabilities> capabilities; // what the collector was told of the agent
    QString failedTurn;                       // the last one whose error was reported

    QByteArray lastPrompt; // a hash of it, to know it when the agent names it again
    // How far its transcript was read for what I wrote, or -1 when it never was.
    qint64 promptsReadTo = -1;
    bool promptAhead = false;  // the hook named the last prompt before the transcript had it
    bool turnLeftWork = false; // something that it began went on after the last turn's end
    bool turnOver = false;     // the agent says when the next one begins, or when it goes on
    // What BrokenTurns needs, for an agent that says nothing of a turn that is broken off.
    struct OpenTurn {
        QString transcript;
        qint64 knownSteps = 0; // what is in it from before the turn, or from before it went on
        qint64 callStep = -1;  // the tool that runs or waits for me, while nothing came since
        friend bool operator==(const OpenTurn &, const OpenTurn &) = default;
    };
    std::optional<OpenTurn> openTurn;
    // When something happened that I may not have seen, the oldest first (SelectedSessions).
    QList<Time> news;
    QList<CiWait> waits;
    TaskList tasks;
    bool tasksChanged = false; // since the collector was told of them
    // The session was resumed, and its list went with its entry when it ended. The collector may
    // still have one, which nobody can follow any more.
    bool tasksLost = false;
    // As Session has them, for the pace of its steps.
    Time tasksSince{};
    Time tasksAt{};
    Time tasksConfirmedAt{};
    TasksRest tasksRest;
    Time compactedAt{};
    QStringList unreadable; // what cannot be read of it, as Event::unreadable
    bool unreadableChanged = false;
    QList<Repository> repositories; // the most recently touched first
    SessionTokens tokens;
    QString model;
    QString effort; // of that model
    qint64 window = 0;
    QString title;             // as Agent::titleOf() has it
    bool titleChanged = false; // since the collector was told of it

    // The reports that go on with this event, after they were paused. To be asked before record(),
    // which takes them up again.
    QList<ResumedReports> resumedBy(const AgentEvent &event) const;
    // What our mod said of the reports that it sends, with one or without.
    void noteOwnReports(const AgentEvent::OwnReports &reports);
    // Takes what an event says of the session. Keeps the last `maxPrompts` prompts.
    void record(const AgentEvent &event, int maxPrompts);
    // What was and what was not as it is known to be.
    void note(const FormatCheck &check);
    // The whole last reply of a turn, when it came from the transcript.
    void noteReply(const Event &event, const QString &text);
    // Whether the turn that seems to begin is the last one, which goes on by itself.
    bool goesOn(const AgentEvent &event) const;
    // Takes what the transcript has that I wrote, for a call of the model. When some of it is new,
    // `event` becomes the turn of that prompt. One of our skills in a turn that runs does not: its
    // reply is that of the work.
    void takePrompts(AgentEvent &event, const TranscriptRead &found);
    // Whether it is of the turn that reports. An agent that works towards a goal begins the next
    // turns with no prompt, and those are work.
    bool isOfReport(const Event &event) const { return reportTurn && event.turnId == reportTurnId; }
    // Whether one of our skills was typed into a turn that works on something else, so that its
    // reply is that work's.
    bool isInOtherTurn(const AgentEvent &event) const;
    // The session worked in these repositories, the most important one first. In those
    // of them that are in `edited`, it edited or committed.
    void touch(const QStringList &touched, const QDateTime &at, const QStringList &edited = {});
    // These repositories are no longer there.
    void forget(const QStringList &gone);

    bool hasSomethingToSummarize() const { return !prompts.isEmpty() || !reply.isEmpty(); }
    // Whether it changed since its last summary, and none was sent or tried within `interval`.
    bool isSummaryDue(std::chrono::minutes interval, const QDateTime &now) const;
    // A summary of what there was after `ofChanges` changes went out, or one by hand.
    void summarized(qint64 ofChanges, const QDateTime &at);
    void summarizedByHand(const QDateTime &at);
    // The same for one of our mod's, which is no reply to a skill that was asked meanwhile.
    void summarizedByMod(const QDateTime &at);

    // How long until a report of how far it is may be written, 0 for now. Nothing when nothing
    // changed since the last one.
    std::optional<std::chrono::milliseconds> untilProgress(std::chrono::minutes interval,
                                                           const QDateTime &now) const;
    void progressed(const Progress &report, const QDateTime &at);
    // It said so itself, and may do so again at an interval, which holds automatic ones back.
    void progressedByHand(const Progress &report, const QDateTime &at);
    // How long its list of tasks may still take, at the pace so far. Nothing when that is not
    // known.
    std::optional<std::chrono::milliseconds> tasksLeft(Time now) const;
    bool mayTasksBeOutOfDate() const;

    bool isWorthAFile() const;
    QJsonObject toJson() const;
    static CachedSession fromJson(const QJsonObject &json);

private:
    void noteSchedule(const AgentEvent &event);
    void noteTurn(const AgentEvent &event);
    void noteRest(const Event &event);
    Session onlyTasks() const;
};

// All sessions that are open on this machine, each with a file of its own in watcher/sessions. An
// entry goes when its session ends, or after a day without an event, or a month while its process
// is known: then Liveness says when it has ended. Only a session's own events
// make one: whatever can outlive the session asks find(), which then gives nothing.
class SessionCache
{
public:
    explicit SessionCache(const AppPaths &paths);

    // Makes the folder and reads the files. A broken one is dropped.
    bool load(const QDateTime &now, QString *error);

    // Null when there is none. A pointer is good until the next call of at() or remove().
    CachedSession *find(const QString &key);
    bool contains(const QString &key) const { return m_sessions.contains(key); }
    // Makes an entry when there is none.
    CachedSession &at(const QString &key);
    QStringList keys() const { return m_sessions.keys(); }
    // After a change. Writes nothing when the file would stay the same.
    void save(const QString &key);
    void remove(const QString &key);
    void prune(const QDateTime &now);

private:
    struct Entry {
        CachedSession session;
        QByteArray written;
    };

    QString fileOf(const QString &key) const;

    QString m_folder;
    QHash<QString, Entry> m_sessions;
};

} // namespace highraven
