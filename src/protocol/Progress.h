#pragma once

#include "protocol/Task.h"
#include "protocol/Time.h"

#include <QJsonObject>
#include <QString>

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
    QString goal;
    QString now; // what it works on
    QString next;
    QList<Task> steps;

    // What it works on: `now`, or else the step in progress, the next one, or the goal.
    QString current() const;

    bool isEmpty() const;

    QJsonObject toJson() const;
    // Within the limits. Nothing when it says nothing at all.
    static std::optional<Progress> fromJson(const QJsonObject &json);
    bool operator==(const Progress &) const = default;
};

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

    bool operator==(const ShownProgress &) const = default;
};

} // namespace highraven
