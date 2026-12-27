#pragma once

#include "protocol/Task.h"
#include "protocol/Time.h"

#include <QJsonObject>
#include <QString>

#include <chrono>
#include <optional>

namespace highraven
{

// How far a session says that it is, when it is asked (docs/protocol.md, "Progress"). It sends what
// it has at hand, so any of it can be missing.
struct Progress {
    std::optional<int> percent; // 0 to 100
    bool isGuess = false;       // the percentage is the agent's; else it was counted
    int done = 0;               // "13/20": of how many things, when it has such a count
    int total = 0;              // 0 for no count
    int etaSeconds = 0;         // until all of it is done, from when it said so; 0 for not known
    int everySeconds = 0;       // how often it reports; 0 when it does so only when it is asked
    QString goal = {};
    QString now = {}; // what it works on
    QString next = {};
    QList<Task> steps = {};

    // What it works on: `now`, or else the step in progress, the next one, or the goal.
    QString current() const;

    bool isEmpty() const;

    QJsonObject toJson() const;
    // Within the limits. Nothing when it says nothing at all.
    static std::optional<Progress> fromJson(const QJsonObject &json);
    bool operator==(const Progress &) const = default;
};

// The longest time that a report may give: more is no rough figure of a session's work.
inline constexpr int kMaxReportSeconds = 7 * 24 * 60 * 60;

// How long a report that is out of date still shows.
inline constexpr std::chrono::hours kOutdatedReportShows{1};

// The share of `done` in `total`, rounded down: only what is all done is 100 %.
int percentOf(qint64 done, qint64 total);

// What a session's line of progress shows: its agent's own list of tasks while it works, or what it
// reported, whichever says more now.
struct ShownProgress {
    bool isReport = false;
    std::optional<int> percent;
    bool isGuess = false;
    int done = 0;
    int total = 0;
    QString step;
    bool isOld = false; // the list may be out of date, or I asked something else since the report
    std::optional<std::chrono::seconds> left; // of a report: Session::reportedLeft()

    bool operator==(const ShownProgress &) const = default;
};

} // namespace highraven
