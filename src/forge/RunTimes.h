#pragma once

#include "forge/ForgeItem.h"
#include "protocol/Time.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// How long a whole run of checks still takes, by earlier ones (docs/collector.md, "The time left of
// a run"). On GitHub a job that waits for others does not show until they are done, so only an
// earlier run tells that more is to come.

// How many seconds a check took when it last passed, by its name.
using CheckDurations = QHash<QString, int>;

// All checks of a commit, once they passed.
struct PastRun {
    struct Job {
        QString name;
        qint64 begin = 0; // seconds after the first one began
        qint64 end = 0;

        bool operator==(const Job &) const = default;
    };
    Time endedAt{};
    QList<Job> jobs;     // by their beginning
    QStringList skipped; // sorted

    QJsonObject toJson() const;
    static PastRun fromJson(const QJsonObject &json);
    bool operator==(const PastRun &) const = default;
};

// Nothing while one goes on or after one failed, without their times, and when nothing ran for long
// in between: then something else set off the later ones.
std::optional<PastRun> pastRunOf(const QList<ForgeCheck> &checks);

// The seconds until all are over, as of `now`, by the earlier runs that are most like this one.
// Below 0 it takes longer than they did, by so much. Nothing when it is not known. One that runs
// and was never seen before is left out, so then it is the least that they take.
std::optional<int> secondsToEnd(const QList<ForgeCheck> &checks, const QList<PastRun> &runs,
                                const CheckDurations &durations, Time now);

} // namespace highraven
