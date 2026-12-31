#pragma once

#include "protocol/BranchPush.h"
#include "protocol/Capabilities.h"
#include "protocol/Failure.h"
#include "protocol/OpenLinks.h"
#include "protocol/Progress.h"
#include "protocol/TagLink.h"
#include "protocol/Task.h"
#include "protocol/Time.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <chrono>
#include <optional>

namespace highraven
{

// What happened in a session, whatever its agent (docs/protocol.md, "Event types").
enum class EventType {
    SessionStart,
    TurnStart,
    InputRequired,
    ToolStart,
    ToolEnd,
    TurnEnd,
    TurnIdle,
    TurnError,
    SubagentStart,
    SubagentEnd,
    ContextCompact,
    SessionEnd,
    Summary,
    PullRequestLink,
    ProgressReport,
    Details,  // more of the session or of a subagent, which changes no state
    Seen,     // I looked at the session outside High Raven, which changes no state either
    CiWaitEnd // the collector's own: it takes none from a Watcher
};

// "turn.end", as the protocol writes it.
QString toText(EventType type);
std::optional<EventType> eventTypeFromText(QStringView text);

// Where a title comes from. A custom one always wins.
enum class TitleSource { None, Prompt, Custom };
QString toText(TitleSource source);
TitleSource titleSourceFromText(QStringView text);

enum class SummarySource { None, Auto, Manual };
QString toText(SummarySource source);
SummarySource summarySourceFromText(QStringView text);

// Where an event comes from (docs/protocol.md, "How it is known").
enum class EventOrigin {
    NotSaid,
    Hook,     // the agent's own hook
    Protocol, // the agent's protocol, as a side source
    Timer,    // silence for too long
    Text,     // read from a reply or a transcript
    Process,  // the agent's process
    Liveness  // looking whether the session is still there
};
QString toText(EventOrigin origin);
EventOrigin eventOriginFromText(QStringView text);

// Whether the agent said it, or it is a guess. Not said counts as announced.
enum class Confidence { NotSaid, Announced, Inferred };
QString toText(Confidence confidence);
Confidence confidenceFromText(QStringView text);

inline constexpr char kReasonPlan[] = "plan";
inline constexpr char kReasonApproval[] = "approval";
inline constexpr qsizetype kMaxOptions = 10;
inline constexpr qsizetype kMaxOption = 80;

// The names of answers as they may be sent: each one line and not too long, and not too many.
QStringList cleanOptions(const QStringList &options);

// What a session waits on me for.
struct Needs {
    // "approval", "plan" (one to approve), "question", "confirmation", "auth" or "other". An
    // agent's own are prefixed, such as "claude:elicitation".
    QString reason;
    QString message; // the question, when there is one
    QString tool;
    QString subagentId;
    // A question that nothing stops for. One that a turn ended with waits while work goes on.
    bool canWait = false;
    QStringList options{}; // the names of the answers that it offers, without what they mean
    int questions = 0;     // how many are asked at once, when more than the one in `message`

    bool isPlan() const;
    QJsonObject toJson() const;
    static Needs fromJson(const QJsonObject &json);
    bool operator==(const Needs &) const = default;
};

// One repository that a session works in.
struct Repo {
    QString dir;    // relative to the session's folder: "." is the folder itself
    QString repo;   // "github.com/example/shop"; empty when not known
    QString branch; // empty when the head is detached
    QString headSha;
    Time touchedAt{};
    Time changedAt{};        // when it last edited a file or committed there, not only looked
    bool isWorktree = false; // not the main checkout, as far as is known
    // Where the head was when the session was first at this branch. The collector notes it: while
    // it is still there, the session has committed nothing.
    QString firstSha{};

    QJsonObject toJson() const;
    static Repo fromJson(const QJsonObject &json);
    bool operator==(const Repo &) const = default;
};

// A session's context size and its token use so far, its subagents' included.
struct Tokens {
    QString model;
    QString effort;     // how hard the model thinks, in the agent's own word; empty when not known
    qint64 context = 0; // of the last reply
    qint64 window = 0;  // of the model; 0 when not known
    qint64 input = 0;
    qint64 cacheWrite = 0;
    qint64 cacheRead = 0;
    qint64 output = 0;

    QJsonObject toJson() const;
    static Tokens fromJson(const QJsonObject &json);
    bool operator==(const Tokens &) const = default;
};

// The cache that an agent's service keeps of a session's context, so that the next prompt need not
// write all of it again.
struct ContextCache {
    Time until{};      // when it goes cold, unless something is asked before
    qint64 tokens = 0; // that a prompt after that writes again; 0 when not known

    QJsonObject toJson() const;
    // Nothing without the time.
    static std::optional<ContextCache> fromJson(const QJsonObject &json);
    bool operator==(const ContextCache &) const = default;
};

// The longest text of what a subagent was started for, in characters.
inline constexpr qsizetype kMaxSubagentTask = 160;

// Event::waitPr when the turn waits on CI for a pull request that is not known.
inline constexpr char kWaitOnCi[] = "ci";
// Event::waitPr when the turn waits on a run of CI that no pull request is known to hold, such as
// that of a pushed tag. The forges' poller never ends it.
inline constexpr char kWaitOnRun[] = "run";

// Event::source of a session that only goes on after a compaction.
inline constexpr char kSourceCompact[] = "compact";
// Event::source of a session that begins as a copy of another one.
inline constexpr char kSourceFork[] = "fork";

// The limits of Event::worryAfter.
inline constexpr std::chrono::milliseconds kLeastWorryAfter = std::chrono::seconds(1);
inline constexpr std::chrono::milliseconds kMostWorryAfter = std::chrono::hours(1);

// One event, as Watcher sends it and the collector logs it. A field that is empty was not said.
struct Event {
    QString id; // unique, and the same for every retry
    EventType type = EventType::ToolEnd;
    QString agent; // "claude"
    QString agentVersion;
    QString nativeEvent; // the agent's own name for it: only shown, never compared
    EventOrigin origin = EventOrigin::NotSaid;
    Confidence confidence = Confidence::NotSaid;
    QString machine;
    // Who the session belongs to: an ID that says nothing by itself, the same on every machine, and
    // where that account is signed in on this one, for people. The collector has its name.
    QString accountId;
    QString accountPlace;
    QString sessionId;      // the agent's own
    QString subagentId;     // for events from inside a subagent, and its start and end
    QString subagentType;   // on its start and end
    QString subagentEffort; // how hard its model thinks, as Tokens has it for the session
    // Details of a subagent: what it was started for, in a few words, and the subagent that started
    // it; empty for the session itself.
    QString subagentTask;
    QString subagentParent;
    QString turnId;
    Time time{};
    QString cwd;
    QString project;
    QString title;
    TitleSource titleSource = TitleSource::None;
    // What the agent can report. On the first event of a session that Watcher sees, whatever its
    // type, and again when it changes: the newest one counts.
    std::optional<Capabilities> capabilities;
    QString source; // SessionStart: how it was opened
    QString reason; // SessionEnd and CiWaitEnd: why
    // SessionEnd: the last sign of the session, when all that is known is that it had ended by
    // `time`. Not set when `time` is when it ended.
    Time lastSeenAt{};
    QString stopReason; // TurnEnd: "end_turn", "cancelled", …
    std::optional<Needs> needs;
    std::optional<Failure> failure; // TurnError, and a TurnEnd with an error: why, when it is known
    QString tool;                   // ToolStart and ToolEnd: the agent's own name for it
    // ToolStart: how long silence after it means nothing, when the agent says. 0 is not said: then
    // the collector's rule counts. Only for an agent whose approvals are inferred.
    std::chrono::milliseconds worryAfter{0};
    std::optional<QList<Repo>> repos; // an empty list says that there are none
    std::optional<OpenLinks> open;    // empty links say that there are none any more
    // The list that the agent keeps of its work, when it changed. Empty when there is none any
    // more.
    std::optional<QList<Task>> tasks;
    // What Watcher cannot read of the session, when it changed: the agent may write it in another
    // way now. "task_list", "tokens", … (docs/protocol.md). Empty when it can read everything
    // again.
    std::optional<QStringList> unreadable;
    QStringList prUrls;
    QList<TagLink> tags;      // ToolEnd and PullRequestLink: those that it pushed, without linkedAt
    QList<BranchPush> pushes; // the same of branches, without pushedAt
    QString waitPr; // TurnEnd: the wait on CI it left armed: an address, kWaitOnCi or kWaitOnRun
    // TurnEnd: something that it started, and that is neither a subagent nor a wait on CI, goes on.
    // The agent goes on by itself once that is over.
    bool background = false;
    // TurnEnd: the agent says that nothing is left to do, and offers to archive the session in its
    // own app.
    bool offersArchive = false;
    // TurnEnd: how many subagents the agent says still run, when it says. It corrects the
    // collector's list, whose starts or ends can be lost.
    std::optional<int> runningSubagents;
    std::optional<Tokens> tokens;
    std::optional<ContextCache> cache; // Details of the session
    // Seen: the time of the last event of the session that I have seen, never after `time`.
    Time seenUntil{};
    QString summary;
    SummarySource summarySource = SummarySource::None;
    int everySeconds = 0;             // Summary: how often one comes, or 0
    Time until{};                     // and when that ends by itself
    std::optional<Progress> progress; // ProgressReport
    // ToolEnd, TurnStart: with it, these reports at an interval go on after a pause.
    QList<ResumedReports> resumes;
    // TurnStart: it only asks for one of our reports, and is no prompt about the work.
    bool forReport = false;
    // TurnStart: the agent's own prompt, not mine, such as the one with which it goes on after work
    // in the background.
    bool isOwnPrompt = false;
    QJsonObject agentData; // the agent's own data, written under the agent's name

    // "claude:<id>", the session's key in the API.
    QString sessionKey() const;

    QJsonObject toJson() const;
    // Reads an event and cleans it: texts are cut to their limits, and fields that its type does
    // not have are dropped. Gives nothing for a malformed one, and says why in `error`, which may
    // be null. Both sides use it, so what Watcher checks here is never refused by the collector.
    static std::optional<Event> fromJson(const QJsonObject &json, QString *error = nullptr);
};

// Puts a session's events in order: by time, then within the same millisecond in the order that a
// session's life has, then by ID. So the order never depends on which one arrived first.
bool happenedBefore(const Event &a, const Event &b);

} // namespace highraven
