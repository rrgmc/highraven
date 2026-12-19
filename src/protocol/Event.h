#pragma once

#include "protocol/OpenLinks.h"
#include "protocol/Time.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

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
    CiWaitEnd // the collector's own: it takes none from a Reporter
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

// What a session waits on me for.
struct Needs {
    // "approval", "question", "confirmation", "auth" or "other". An agent's own are prefixed, such
    // as "claude:elicitation".
    QString reason;
    QString message; // the question, when there is one
    QString tool;
    QString subagentId;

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

    QJsonObject toJson() const;
    static Repo fromJson(const QJsonObject &json);
    bool operator==(const Repo &) const = default;
};

// A session's context size and its token use so far, its subagents' included.
struct Tokens {
    QString model;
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

// Event::waitPr when the turn waits on CI for a pull request that is not known.
inline constexpr char kWaitOnCi[] = "ci";

// Event::source of a session that only goes on after a compaction.
inline constexpr char kSourceCompact[] = "compact";

// One event, as Reporter sends it and the collector logs it. A field that is empty was not said.
struct Event {
    QString id; // unique, and the same for every retry
    EventType type = EventType::ToolEnd;
    QString agent; // "claude"
    QString agentVersion;
    QString nativeEvent; // the agent's own name for it
    QString machine;
    QString account;
    QString sessionId;    // the agent's own
    QString subagentId;   // for events from inside a subagent, and its start and end
    QString subagentType; // on its start and end
    QString turnId;
    Time time{};
    QString cwd;
    QString project;
    QString title;
    TitleSource titleSource = TitleSource::None;
    QString source;     // SessionStart: how it was opened
    QString reason;     // SessionEnd and CiWaitEnd: why
    QString stopReason; // TurnEnd: "end_turn", "cancelled", …
    std::optional<Needs> needs;
    QString tool;
    std::optional<QList<Repo>> repos; // an empty list says that there are none
    std::optional<OpenLinks> open;    // empty links say that there are none any more
    QStringList prUrls;
    QString waitPr; // TurnEnd: the wait on CI it left armed, an address or kWaitOnCi
    std::optional<Tokens> tokens;
    QString summary;
    SummarySource summarySource = SummarySource::None;
    QJsonObject agentData; // the agent's own data, written under the agent's name

    // "claude:<id>", the session's key in the API.
    QString sessionKey() const;

    QJsonObject toJson() const;
    // Reads an event and cleans it: texts are cut to their limits, and fields that its type does
    // not have are dropped. Gives nothing for a malformed one, and says why in `error`, which may
    // be null. Both sides use it, so what Reporter checks here is never refused by the collector.
    static std::optional<Event> fromJson(const QJsonObject &json, QString *error = nullptr);
};

// Puts a session's events in order: by time, then within the same millisecond in the order that a
// session's life has, then by ID. So the order never depends on which one arrived first.
bool happenedBefore(const Event &a, const Event &b);

} // namespace highraven
