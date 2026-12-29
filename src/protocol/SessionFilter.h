#pragma once

#include "protocol/Session.h"

#include <QJsonObject>
#include <QStringList>

#include <chrono>

namespace highraven
{

// The one value of SessionFilter::active.
inline constexpr char kActiveNow[] = "now";

// Which sessions a panel shows (docs/design.md, "Panel settings"). The UI applies it to the copy
// that it holds, and the collector to the activity and the hours, so that both mean the same.
//
// {"status": {"include": ["working"], "exclude": ["ended"]}, "category": {"include": ["Work"]},
//  "max_age_seconds": 86400}
//
// A session that I set aside is not one of those that need me: a filter that asks for nothing else
// leaves it out. One that asks for others too still has it. The same goes for one whose level
// leaves out what it waits for (Session::isLeftOut()).
struct SessionFilter {
    // The values of one field are alternatives. An exclusion always wins.
    struct Field {
        QStringList include; // empty lets every value in
        QStringList exclude;

        bool matches(const QString &value) const { return matchesAny({value}); }
        // `names` are those that one value goes by.
        bool matchesAny(const QStringList &names) const;
        bool isEmpty() const { return include.isEmpty() && exclude.isEmpty(); }
        bool operator==(const Field &) const = default;
    };

    // Each field narrows the others.
    // For an entry of the feed or an hour, the status that the session had then. "set_aside" alone
    // is of now, as nothing tells when I did that. "needs_approval" is a part of "needs_you"
    // (kNeedsApproval).
    Field status;
    Field project;
    Field machine;
    Field account;
    Field category; // by name, whatever its case; "" is Uncategorized
    Field agent;
    Field attention; // the ID of its level; "" is the default one
    // The IDs of what is turned on. A session can have several: one that it has is enough for each
    // of the two lists. narrowedBy() takes them as one value, so two filters that ask for
    // different ones let in nothing.
    Field switches;
    // kActiveNow for one in which something happens now (isActiveNow()), also for an entry of the
    // feed or an hour.
    Field active;
    std::chrono::seconds maxAge{0}; // since the session's last event; 0 for any age

    bool isEmpty() const { return *this == SessionFilter(); }
    // What it lets in changes with the clock alone.
    bool goesByTime() const { return maxAge.count() > 0 || !active.isEmpty(); }
    // For an entry of the feed or an hour, `asOf` is the status that the session had then. The age
    // is not looked at.
    bool matches(const Session &session, const StatusThen &asOf, Time now) const;
    bool matches(const Session &session, Time now) const;

    // The filter that lets in what both let in, whatever the order. Where the two ask for different
    // values of a field, it lets nothing in.
    SessionFilter narrowedBy(const SessionFilter &other) const;

    QJsonObject toJson() const;
    static SessionFilter fromJson(const QJsonObject &json);
    bool operator==(const SessionFilter &) const = default;

private:
    bool matchesRest(const Session &session, Time now) const; // all but the status and the age
};

} // namespace highraven
