#pragma once

#include "protocol/Rules.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include <chrono>
#include <optional>

namespace highraven
{

// "notify" in the collector's config.json and in its settings (docs/protocol.md, "Settings"): which
// kinds of notices are on, how long a wait is left alone first, which computers show them, and when
// they go to phones (docs/collector.md, "Notifications").
struct NoticeRules {
    enum class Computers {
        InUse, // the one with the latest keyboard or mouse input
        All
    };
    // The viewers and ntfy (docs/collector.md, "Phones only when away").
    enum class Phones {
        Always,
        Away // when no computer was used for `awayAfter`. Only with Computers::InUse
    };

    bool needsInput = true;
    bool mayNeedInput = true; // a guess, where the agent does not say so. Only with needsInput
    bool error = false;
    bool stuck = false;
    bool ciFailed = false; // decided from what the forges say
    bool prMerged = false;
    // From the session's status (docs/protocol.md, "Status").
    bool prBlocked = true;
    bool readyToMerge = true;
    bool allMerged = true;
    bool tagPassed = true;
    bool pushed = false; // a session can push many times as it works
    bool notLanded = false;
    // While the session is stopped until I act, and for a question that can wait, which never comes
    // sooner than the others.
    std::chrono::milliseconds after = std::chrono::seconds(5);
    std::chrono::milliseconds canWaitAfter = std::chrono::minutes(1);
    std::chrono::milliseconds mayNeedInputAfter = std::chrono::minutes(3);
    Computers computers = Computers::InUse;
    Phones phones = Phones::Always;
    std::chrono::milliseconds awayAfter = std::chrono::minutes(5);

    // Whether the kind of that name, as in Notice::kind, is on.
    bool isOn(QStringView kind) const;
    // How long a wait of that kind is left alone. `canWait` is Needs::canWait of its question.
    std::chrono::milliseconds afterFor(QStringView kind, bool canWait = false) const;

    // Reads {"error": true, "after": "2m"}. What is not there keeps its default. Gives nothing for
    // a wrong name or value, and says which in `error`.
    static std::optional<NoticeRules> fromJson(const QJsonValue &json, QString &error,
                                               Rules::Unknown unknown = Rules::Unknown::Refuse);
    // All of it, as fromJson() reads it.
    QJsonObject toJson() const;
    // Puts what differs from `before` into `json`, so that fromJson() gives it back.
    void writeChanges(const NoticeRules &before, QJsonObject &json) const;

    bool operator==(const NoticeRules &) const = default;
};

} // namespace highraven
