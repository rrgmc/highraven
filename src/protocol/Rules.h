#pragma once

#include <QJsonObject>
#include <QString>

#include <chrono>
#include <optional>

namespace highraven
{

// The limits of docs/collector.md, "Clocks". 0 turns a rule off.
struct Rules {
    using Duration = std::chrono::milliseconds;

    Duration stuck = std::chrono::minutes(20);
    // Longer, since the agent wakes by itself when its work in the background is over. A question
    // that waits beside that work is not held back for it (SessionTimeline::stuckLimit()).
    Duration backgroundStuck = std::chrono::minutes(45);
    Duration subagentQuiet = std::chrono::hours(1);
    Duration ciWait = std::chrono::hours(2);
    // How long a tool may be silent before it counts as waiting for my approval, where the agent
    // announces none.
    Duration silentTool = std::chrono::seconds(20);
    // How long a trouble of a session's pull requests waits beside its status once the session has
    // stopped working, before it is the status (docs/protocol.md, "Status").
    Duration prAfterWork = std::chrono::minutes(1);
    // How long news that I have not seen stays marked with the badge "New" (docs/collector.md, "Seen
    // and unseen").
    Duration newBadge = std::chrono::minutes(1);
    Duration stale = std::chrono::hours(12);
    Duration archiveEnded = std::chrono::hours(1);
    Duration archiveIdle = std::chrono::days(7);
    // Longer than the 30 days that a queue waits: so every ID that a queue can repeat is still
    // known, and the history of a long trip is whole.
    Duration keepEvents = std::chrono::days(35);
    // How long an archived session is kept after its last sign of life. See sessionsKeptFor().
    Duration keepSessions = std::chrono::days(365);

    // What counts of keepSessions: never less than keepEvents, so that no event of a deleted
    // session is in the log or can still be taken into it. 0 keeps them forever, as it does when
    // the events are kept forever.
    Duration sessionsKeptFor() const;

    // How often the clocks are looked at: a tenth of the stuck limits, between 1 and 30 s.
    Duration tickInterval() const;

    // What fromJson() makes of a name that it does not know.
    enum class Unknown {
        Refuse,
        Skip // as from a newer collector
    };

    // Reads "rules" of config.json: {"stuck": "20m", "keep_events": "35d"}. What is not there keeps
    // its default. Gives nothing for a wrong name or value, and says which in `error`.
    static std::optional<Rules> fromJson(const QJsonObject &json, QString &error,
                                         Unknown unknown = Unknown::Refuse);
    // Every rule, as fromJson() reads it.
    QJsonObject toJson() const;
    // Puts what differs from `before` into `json`, so that fromJson() gives it back.
    void writeChanges(const Rules &before, QJsonObject &json) const;

    bool operator==(const Rules &) const = default;
};

// "90s", "20m", "12h" or "35d", and "0" for none. Nothing for anything else.
std::optional<std::chrono::milliseconds> durationFromText(const QString &text);
// The way back, for whole seconds.
QString durationToText(std::chrono::milliseconds duration);

} // namespace highraven
