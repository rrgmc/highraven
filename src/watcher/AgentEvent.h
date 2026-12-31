#pragma once

#include "protocol/Event.h"
#include "watcher/FormatCheck.h"
#include "watcher/SessionProcess.h"
#include "watcher/ToolCall.h"

#include <QString>

#include <optional>

namespace highraven
{

struct HandOver;
enum class ListedSession;

// Event::stopReason of a turn that its user broke off.
inline const QString kStopCanceled = QStringLiteral("cancelled");

// What one of our skills has a session reply with.
enum class Report { None, Summary, Progress };

// What an agent's hook says, read by that agent's adapter (Agent.h). The neutral event is what
// leaves the machine; the rest is for the work on it here, and never sent.
struct AgentEvent {
    // With its ID, time, session and folder, and what the input alone says. No machine, project or
    // repositories yet.
    Event event;

    FormatCheck check; // of what the adapter looked for in the hook

    SessionProcess process; // what runs the session

    QString configFolder; // the agent's, of this session's account; empty for its usual one
    // The account of a session that the agent's desktop app signs in itself, whatever account its
    // config folder has.
    struct AppAccount {
        QString email;
        QString organization;
        QString place; // the app's name, for people
    };
    std::optional<AppAccount> appAccount;
    // It may be such a session or not, so what is known of it already counts.
    bool isAccountUnsure = false;

    QString prompt; // TurnStart: what I wrote
    // TurnStart: the agent says the same when it goes on by itself, because work that its last turn
    // left in the background is over. Then the prompt is still the last one. TurnEnd: such an agent
    // always says when it goes on, so a tool that ends before that is one that was left.
    bool mayGoOnByItself = false;
    // Such an agent calls its model, as a TurnStart or a ToolEnd. The transcript may have something
    // that I wrote since the last call, also into a turn that runs, which the hook does not say.
    bool promptInTranscript = false;
    // Whether to ask Agent::titleOf() now.
    bool titleInNotes = false;
    // TurnStart: the prompt is the agent's own, not mine: it goes on by itself, as work that its
    // last turn left in the background has ended, or another session wrote to it. It gives no
    // title, and leaves the waits on CI. Event::isOwnPrompt says it to the collector.
    bool isOwnPrompt = false;
    // The prompt runs one of our own skills, or the agent itself did (ToolEnd), so the turn's reply
    // is that report (docs/watcher.md, "On demand").
    Report report = Report::None;
    // The same: it sets up reports at an interval, or ends them (`everySeconds` is 0). Only for an
    // agent that can go on at one.
    struct Schedule {
        Report of = Report::None;
        int everySeconds = 0;
        int lastsSeconds = 0; // 0 for no end that was named
    };
    std::optional<Schedule> schedule;
    // ToolEnd: the agent took a prompt that it had scheduled off its list.
    bool endsSchedule = false;
    // ToolEnd: the agent scheduled a prompt that asks for this report, as when it goes on with a
    // schedule that it had paused.
    Report schedules = Report::None;
    // ProgressReport, Summary: our mod had the agent asked for it beside the conversation, and does
    // so at an interval. With `ends` that is over, and the event may have no report.
    struct OwnReports {
        Report of = Report::Progress;
        int everySeconds = 0;
        Time until{};          // or not set, for no end that was named
        bool isPaused = false; // none comes until the session works again
        bool ends = false;
    };
    std::optional<OwnReports> ownReports;
    // TurnStart: the prompt runs one of our own skills, also only to end its schedule.
    bool isForReport = false;
    QString reply;                // TurnEnd: the whole last reply
    std::optional<ToolCall> call; // ToolEnd
    // ToolEnd: the call says what the turn will end by asking me, or with an empty text that it
    // asks nothing. InputRequired: what it asks, when that is asked until I answer it, whatever
    // the session does meanwhile; a ToolEnd with an empty text is the answer.
    std::optional<QString> question;
    QStringList options; // the answers that this question offers
    int questions = 0;   // how many are asked at once, as Needs has it
    // ToolEnd: the agent does not stop for the answer to it.
    bool questionCanWait = false;
    // ToolEnd: that question only offers to archive the session, as nothing is left to do there. An
    // agent whose turn's end says so itself sets Event::offersArchive.
    bool offersArchive = false;
    // TurnEnd: the agent says that something other than a subagent goes on, and that it will go on
    // itself after that. Only for an agent whose Event::background does not say so already.
    bool leavesWork = false;
    // TurnEnd: what of that watches CI, and so ends by itself (ciWatchOf). It is not in
    // `leavesWork`.
    QList<CiWait> ciWatches;

    QString transcript; // the session's
    // What the hook could not say, and the transcript does: whether the session can be opened
    // remotely; whether a model answers this InputRequired, so that nobody has to; whether this
    // TurnError has ended the turn `turn`, or a new try went on with it.
    bool remoteInTranscript = false;
    bool reviewInTranscript = false;
    bool failureInTranscript = false;
    // The same for why this TurnError happened. Its Event::failure is what the hook says of it.
    bool failureReasonInTranscript = false;
    // TurnEnd: the whole last reply is in the transcript, not in `reply`.
    bool replyInTranscript = false;
    // Where the agent does not say that a turn was broken off, for BrokenTurns: how many steps the
    // transcript had when the turn went on, and which one a tool's start is. -1 is not said. Where
    // the steps have no numbers, the time in ms takes their place (TranscriptStep).
    qint64 knownSteps = -1;
    qint64 callStep = -1;
    // The same for an approval and for the end of the call that it was about, where the agent can
    // run several at once.
    QString callId;
    // The agent says over and over whether an approval of the session is open, and this is that:
    // an InputRequired, or a ToolEnd when none is. It is news only when it has changed.
    bool isApprovalState = false;
    // Said from inside the session, and no event: what it does now. Of `event` only the agent, the
    // session and the time are set then.
    std::optional<ListedSession> sessionState;
    QString subagentTranscript; // SubagentEnd: the subagent's own
    QString model;              // as the hook says, when it does
    QString effort;             // beside it, for the session and for a subagent
    qint64 window = 0;
};

// The adapter of the agent that `handOver` names. Nothing when the hook says nothing of a session,
// or when no adapter knows the agent.
std::optional<AgentEvent> readAgentEvent(const HandOver &handOver);

// Makes `prompt`, which I wrote, the one that this TurnStart has: a title, or one of our skills.
void setPrompt(AgentEvent &read, const QString &prompt);

// Adds where the session can be opened from any computer, by its agent's ID for that; none with an
// empty one.
void addRemoteLinks(Event &event, const QString &remoteSession);

// An event's ID, from the one of its hook. One hook can make several events, and a hook that is
// handled again makes the same ones, so a collector counts them once.
QString eventId(const HandOver &handOver, const char *what);

} // namespace highraven
