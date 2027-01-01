#pragma once

#include "protocol/Attention.h"
#include "protocol/Category.h"
#include "protocol/Event.h"
#include "protocol/Forge.h"
#include "protocol/OpenLinks.h"
#include "protocol/Progress.h"
#include "protocol/SessionState.h"
#include "protocol/SessionStatus.h"
#include "protocol/Task.h"
#include "protocol/Time.h"
#include "protocol/WorkStatus.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <chrono>
#include <optional>

namespace highraven
{

// How long a session rested since its list of tasks began: all that is no working time
// (docs/protocol.md, "When a list of tasks may end").
struct TasksRest {
    qint64 done = 0; // seconds, while it was at the steps that are finished
    qint64 step = 0; // since then, in the rests that are over
    Time since{};    // when the rest that goes on now began

    bool operator==(const TasksRest &) const = default;
};

// How long a list of tasks may still take once the step in progress has taken `after`, by the lists
// that are over: half of those took between `least` and `most` from then on. In seconds of work
// (docs/protocol.md, "When a list of tasks may end").
struct TasksEstimate {
    qint64 after = 0;
    qint64 least = 0;
    qint64 most = 0;

    QJsonObject toJson() const;
    static TasksEstimate fromJson(const QJsonObject &json);
    bool operator==(const TasksEstimate &) const = default;
};

// How a stretch of a session's life was spent, in seconds (docs/collector.md, "Working time").
struct WorkTimes {
    qint64 worked = 0;
    qint64 waiting = 0; // for my answer: a question, a permission prompt or an error
    qint64 idle = 0;
    qint64 background = 0; // the part of `worked` while only subagents or its own tasks ran

    bool isEmpty() const { return worked == 0 && waiting == 0 && idle == 0; }
    // worked_seconds, waiting_seconds, idle_seconds, background_seconds
    void writeTo(QJsonObject &json) const;
    static WorkTimes readFrom(const QJsonObject &json);
    bool operator==(const WorkTimes &) const = default;
};

// A pull or merge request that a session linked.
struct PullLink {
    QString url;
    QString repo; // "github.com/example/shop"
    int number = 0;
    Time linkedAt{}; // the last time

    QJsonObject toJson() const;
    static PullLink fromJson(const QJsonObject &json);
    bool operator==(const PullLink &) const = default;
};

// How long a subagent that ended is still listed, and how many are at most.
inline constexpr std::chrono::minutes kEndedSubagentStays{5};
inline constexpr qsizetype kMaxSubagentRuns = 30;

// One subagent that runs, or that ended a short time ago. What is empty is not known.
struct SubagentRun {
    QString id;
    QString type;     // "Explore"
    QString task;     // what it was started for, in a few words
    QString parentId; // the subagent that started it; empty for the session itself
    QString effort;   // as Tokens has it
    Time startedAt{};
    Time endedAt{}; // not set while it runs

    QJsonObject toJson() const;
    static SubagentRun fromJson(const QJsonObject &json);
    bool operator==(const SubagentRun &) const = default;
};

// One session, as GET /sessions and the live stream give it.
struct Session {
    QString id; // "claude:<the agent's ID>"; treat it as opaque
    QString agent;
    QString agentVersion;
    QString machine;
    QString account; // its name, as the collector has it; empty while it has none
    QString accountId;
    QString accountPlace; // where it is signed in on that machine
    QString project;
    QString cwd;
    QString title;                               // mine, when I renamed it
    TitleSource titleSource = TitleSource::None; // of the agent's own title
    // I renamed it in High Raven, and the agent knows nothing of that (docs/protocol.md, "My own
    // titles"). `originalTitle` is then the agent's own title, which can be empty.
    bool isRenamed = false;
    QString originalTitle;

    SessionState state = SessionState::Unknown;
    Time stateSince{};
    // How the state is known: the agent's own name of the event, where that came from, and whether
    // it is a guess.
    QString stateEvent;
    EventOrigin stateOrigin = EventOrigin::NotSaid;
    Confidence stateConfidence = Confidence::NotSaid;
    // For a state that the silence after an event led to: when that event happened. For an end
    // whose time is not known: when the session was last heard of.
    Time stateEventAt{};
    // While the state is NeedsInput, and for a question that can wait also in Background.
    std::optional<Needs> needs;
    // It works only on a report, and the question that it waited with is still open.
    bool stillAsks = false;
    std::optional<Failure> failure; // while the state is Error: why, when it is known
    // Why the last turn ended, when it was not simply done: "cancelled" when I broke it off. Until
    // the session goes on.
    QString stopReason;
    int subagents = 0; // running now
    // Those that are known one by one, by their start: fewer than run when a start was not seen.
    QList<SubagentRun> subagentRuns;
    QString waitPr;             // the CI wait: an address, kWaitOnCi, kWaitOnRun, or empty
    bool background = false;    // something else that the last turn started goes on
    bool offersArchive = false; // as Event has it, until the session goes on
    Time waitSince{};

    // Not set for a session that is known only from a summary.
    Time startedAt{};
    Time lastEventAt{};
    Time lastPromptAt{}; // also one of the agent's own, but none for a report
    // My own last prompt about the work: neither one of the agent's own nor one for a report. Not
    // set while there is none.
    Time myPromptAt{};

    QString summary;
    Time summaryAt{};
    SummarySource summarySource = SummarySource::None;
    // How often it sends one, and when that ends by itself. 0 when it does so only when it is
    // asked.
    int summaryEverySeconds = 0;
    Time summaryUntil{};
    // When its summaries went on after a pause, if none came since. The next one is due one
    // interval after it.
    Time summaryResumedAt{};

    std::optional<Progress> progress; // the last one that it reported
    Time progressAt{};
    Time progressResumedAt{}; // the same of its reports

    QList<Repo> repos;        // most recently touched first
    QList<PullLink> pulls;    // most recently linked first
    QList<TagLink> tags;      // most recently pushed first
    QList<BranchPush> pushes; // the same of branches
    std::optional<Tokens> tokens;
    std::optional<ContextCache> cache; // as of its last turn's end
    OpenLinks open;
    QList<Task> tasks;       // the list that the agent keeps of its work
    Time tasksAt{};          // when the agent last changed it
    Time tasksConfirmedAt{}; // when it last sent the same one again, since then
    Time tasksSince{};       // when this list began: what its steps took is counted from here
    TasksRest tasksRest;     // what the pace of its steps leaves out
    // For the step in progress, the lowest `after` first. Empty while too few lists are over.
    QList<TasksEstimate> tasksEstimates;
    Time compactedAt{};      // when the context of its own agent was last compacted
    QStringList unreadable;  // what Watcher cannot read of it, as in Event
    QList<RepoStatus> forge; // what the forges say about them
    QJsonObject agentData;   // the agent's own data, under its name in the JSON
    std::optional<Capabilities> capabilities; // nothing when its agent never said

    // Worked out by the collector when it answers.
    SessionStatus status;
    std::optional<WorkStatus> work; // how its pull requests and branch stand, never in the status
    // What it waits for me for, as long as it does: the ID of the event that asked, or that it
    // failed with, or of its silence. PUT /sessions/{id}/aside names it. Empty while it does not
    // need me.
    QString wait;
    // The level that I gave it by hand. None for the default one, and once it has ended.
    std::optional<SessionAttention> attention;
    // When the oldest news was that I have not seen: that it needs me, failed or finished a turn
    // (docs/collector.md, "Seen and unseen"). Not set while there is none, nor for a session that
    // is archived or whose level hides its news.
    Time unseenSince{};
    // How far I have seen it, by the clock of its computer. Not set when I never looked.
    Time seenUntil{};
    QStringList switches; // the IDs of those that I turned on
    bool stuck = false;   // possibly
    bool stale = false;
    bool archived = false;
    SessionCategory category;
    WorkTimes times; // as far back as the log goes

    // It may wait for me: a guess, where the agent does not say so.
    bool mayNeedInput() const
    {
        return state == SessionState::NeedsInput && stateConfidence == Confidence::Inferred;
    }
    // It waits for me, which is no guess, and nothing I said of it leaves that out.
    bool surelyNeedsMe() const
    {
        return state == SessionState::NeedsInput && !mayNeedInput() && !isLeftOut();
    }
    // It stopped for a permission to use a tool. Never of a guess, nor of a plan to approve, which
    // is more like a question.
    bool needsApproval() const
    {
        return state == SessionState::NeedsInput && !mayNeedInput() && needs &&
               needs->reason == QLatin1String(kReasonApproval);
    }
    // It asked something, and goes on without the answer for now.
    bool asksMeanwhile() const { return state == SessionState::Background && needs.has_value(); }
    // It needs me, and I said that I see to it later (docs/protocol.md, "Setting a session aside").
    bool isSetAside() const { return status.kind == SessionStatus::Kind::SetAside; }
    // What it waits for is not to count, as I set it aside or gave it a level that leaves it out.
    // Also true with a level while it waits for nothing.
    bool isLeftOut() const { return isSetAside() || (attention && !attention->counts); }
    // Its level keeps it out of my way: dimmed, and with nothing that counts. It goes after the
    // others then (docs/protocol.md, "Attention").
    bool isApart() const { return attention && attention->dimmed && !attention->counts; }
    // Its level puts it off, as On Hold and Muted do, and it asked nothing new that counts. A list
    // can have these last. A collector from before `held` says it only of those that are apart.
    bool isPutOff() const
    {
        return attention && (attention->held || attention->dimmed) && !attention->counts;
    }
    bool isFavorite() const { return switches.contains(kFavoriteSwitch); }
    // It has news from after I last looked. It says nothing of whose move it is.
    bool isUnseen() const { return isSet(unseenSince); }
    // The session was asked something after its summary was written.
    bool isSummaryOutdated() const { return !summary.isEmpty() && summaryAt < lastPromptAt; }
    // The agent may have lost its list of tasks with its context: a step goes on in it, and the
    // agent did not send it after the last compaction (docs/protocol.md, "How old a list of tasks
    // is").
    bool tasksMayBeOutOfDate() const
    {
        return isSet(compactedAt) && !isOver(tasks) && compactedAt >= tasksAt &&
               compactedAt >= tasksConfirmedAt;
    }

    // I asked it something after it reported its progress. A prompt of its own goes on with the
    // same work.
    bool wasAskedSinceReport() const { return progress && progressAt < myPromptAt; }
    // Its age counts from here. It paused its reports while it waited for me, and did no work
    // meanwhile, so the last one is as good as new when they go on.
    Time progressCountsFrom() const { return std::max(progressAt, progressResumedAt); }
    // It counted other things than the steps of its list, or its list as it stood at another time.
    bool reportsAnotherCount() const
    {
        return progress && progress->total > 0 && !tasks.isEmpty() &&
               (progress->total != tasks.size() || progress->done != completedTasks(tasks));
    }
    // And no newer report is about to come: one that reports at an interval may leave out one.
    bool isProgressOutdated(Time now) const;
    // There is a report to show. Once I asked something else, one of 100% is dropped at once, and
    // any other after a while (docs/protocol.md, "Progress").
    bool hasReportToShow(Time now) const;
    // When its next progress report or summary comes, when they do at an interval.
    std::optional<ReportSchedule> progressSchedule(Time now) const;
    std::optional<ReportSchedule> summarySchedule(Time now) const;
    // How long it may still need, by what it reported (docs/protocol.md, "Progress"). Below 0
    // for how long that time is over while it still works. Nothing when it did not say, or when the
    // report says nothing of now.
    std::optional<std::chrono::seconds> reportedLeft(Time now) const;
    // How long its checks that go on, goingChecks(), still run, the longest of them. From 0
    // down when they are overdue, as Checks::left() says. Beside its list or its report.
    std::optional<std::chrono::seconds> checksLeft(Time now) const;
    // The checks that go on of its open pull requests, of its tags and of a branch without a pull
    // request, but not those of the default branch, which are not its own. Those of one commit
    // count once. None whose last poll is so old that nobody knows whether they still run.
    struct GoingChecks {
        const Checks *checks = nullptr;
        Time polledAt{};
    };
    QList<GoingChecks> goingChecks(Time now) const;
    // What its line of progress shows (docs/protocol.md, "Progress"). Nothing when neither its list
    // of tasks nor a report says anything of now, and no checks go on.
    std::optional<ShownProgress> shownProgress(Time now) const;
    // Only how far those checks are. Nothing for one that stopped before its list was done, as that
    // says more.
    std::optional<ShownProgress> checksProgress(Time now) const;
    // Only how far its list of tasks is, whatever the session does.
    ShownProgress tasksProgress() const;
    // The same of one that stopped before its list was done, in gray, with the time left of what
    // still goes on. Nothing when it did not stop so, or when its report is newer than the list.
    std::optional<ShownProgress> stoppedProgress(Time now) const;
    // What a row shows as its time left: from one of those, or else of its pull request in a merge
    // queue, the longest of them. Nothing when it shows none.
    std::optional<ShownProgress> shownLeft(Time now) const;

    // Until when the pace of its list counts: the start of the step in progress, or the last change
    // of the list when none goes on.
    Time stepsDoneAt() const;
    // How long its list of tasks may still take, by the lists that are over (docs/protocol.md,
    // "When a list of tasks may end"). Nothing while it rests, with too few lists to go by, or with
    // a list that may be out of date.
    struct ListLeft {
        std::chrono::seconds least{0};
        std::chrono::seconds most{0};
    };
    std::optional<ListLeft> listLeft(Time now) const;
    // The same at the pace of the steps that it finished, for where the other lists are not known.
    // As a rule that is too short. Nothing without a finished step to go by.
    std::optional<std::chrono::milliseconds> leftAtPace(Time now) const;

    QJsonObject toJson() const;
    static Session fromJson(const QJsonObject &json);

private:
    // Its own list's or checks' time, when its report gives none or one that is over.
    void addLeft(ShownProgress &shown, Time now) const;
};

} // namespace highraven
