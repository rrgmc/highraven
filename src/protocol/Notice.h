#pragma once

#include "protocol/Failure.h"
#include "protocol/Time.h"
#include "protocol/WorkStatus.h"

#include <QJsonObject>
#include <QString>

#include <optional>

namespace highraven
{

// Something the collector decided to tell me (docs/collector.md, "Notifications"). It is sent as
// these separate fields, never as finished text.
struct Notice {
    qint64 id = 0; // grows, and is never used again
    QString kind;  // "needs_input", "may_need_input", "error", "stuck", "ci_failed", "pr_merged",
                   // "pr_blocked", "ready_to_merge", "all_merged", "tag_passed", "pushed",
                   // "not_landed", "turn_finished",
                   // and Watcher's own "main_away", which no collector sends
    Time time{};
    QString sessionId;
    QString title;
    QString project;
    QString machine;
    QString question;               // when the session waits on one
    QString reason;                 // what the session waits for, as Needs::reason has it
    std::optional<Failure> failure; // for "error": why, when it is known
    WorkStatus status;              // for the kinds that tell of it: which pull request, and why
    QString waitEventId; // the ID of the event that began the wait, the same on every collector
    // A machine asks before it shows it, so that only the one in use does (docs/protocol.md,
    // "Claiming a notice"). One that does not know this shows it.
    bool mustClaim = false;

    QJsonObject toJson() const;
    static Notice fromJson(const QJsonObject &json);
    bool operator==(const Notice &) const = default;
};

} // namespace highraven
