#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QList>
#include <QString>

#include <chrono>
#include <optional>

namespace highraven
{

// One limit of an account's plan, as far as its agent says it (docs/protocol.md, "Account usage").
struct UsageLimit {
    static constexpr int kMostMinutes = 366 * 24 * 60;
    static constexpr int kMostText = 64;

    int minutes = 0;         // how long it lasts; 0 when that is not known, and then it has a name
    QString name;            // the agent's own, only without `minutes`
    QString scope;           // the model or models that it is for; empty for everything
    std::optional<int> used; // percent, 0 to 100; nothing when it could not be read
    Time resetsAt{};         // when it starts again, when that is known

    // What there is to show of it at a moment. After it started again, what was used belongs to the
    // time before, and nobody knows what is used now.
    enum class Shown { Used, Unknown, StartedAgain };
    Shown shownAt(Time now) const;

    QJsonObject toJson() const;
    bool operator==(const UsageLimit &) const = default;
};

// What an agent said once of how much of one account's plan is used.
struct UsageReading {
    // Why there are no limits.
    enum class Trouble {
        None,
        NoPlan,     // the account has none, as with a key
        Unreadable, // the answer has another form than is known
        NoAnswer    // also for one that only a newer watcher knows
    };
    static constexpr int kMostLimits = 20;
    static constexpr int kMostInRequest = 20;
    // From then on it is shown as old.
    static constexpr auto kOld = std::chrono::minutes(30);

    QString agent;
    QString accountId;    // Event::accountId
    QString accountPlace; // where it is signed in, for people
    QString machine;      // the one that took it, as GET /usage gives it; not in a request
    Time takenAt{};
    QList<UsageLimit> limits;
    Trouble trouble = Trouble::None;

    bool isOldAt(Time now) const { return now - takenAt > kOld; }

    QJsonObject toJson() const;
    // For what a caller sends. Gives nothing for what is wrong, and says what in `error`. What it
    // does not know is skipped.
    static std::optional<UsageReading> checked(const QJsonObject &json, QString &error);
    // For what a collector gives: skips a limit that it cannot use, as a newer one may know more.
    static UsageReading fromJson(const QJsonObject &json);

    bool operator==(const UsageReading &) const = default;
};

} // namespace highraven
