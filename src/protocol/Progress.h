#pragma once

#include "protocol/Task.h"
#include "protocol/Time.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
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
    // What the session waits for with nobody knowing how long, such as "!123 merges". The time left
    // is then only of the work that follows, and stands still. Never without such a time.
    QString after = {};
    // How often it reports, and when that ends by itself. 0 when it does so only when it is asked.
    int everySeconds = 0;
    Time until{};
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
// One of these in JSON, or 0 for one that cannot be.
int reportSeconds(const QJsonObject &json, QLatin1StringView key);

// A report that comes at an interval: when the next one does, unless the last one was sent, and
// when they end by themselves, when they do.
struct ReportSchedule {
    std::optional<Time> due;
    std::optional<Time> ends;

    bool operator==(const ReportSchedule &) const = default;
};
// By a report of `at`, or by when they went on after a pause. Nothing when none is to come any
// more: the time is over, or one was left out.
std::optional<ReportSchedule> scheduleAfter(Time at, int everySeconds, Time until, Time now);

// The reports of a session go on at their interval, after they paused while a question waited for
// me.
struct ResumedReports {
    bool areSummaries = false; // else those of its progress
    int everySeconds = 0;
    Time until{}; // as in Progress

    QJsonObject toJson() const;
    // Nothing without an interval, or for reports that are not known.
    static std::optional<ResumedReports> fromJson(const QJsonObject &json);
    // Those of one event: an object for one, as before there could be two, else an array.
    static QJsonValue listToJson(const QList<ResumedReports> &list);
    static QList<ResumedReports> listFromJson(const QJsonValue &json);
    bool operator==(const ResumedReports &) const = default;
};

// How long a report shows at most once I asked something else, counted from the report,
// or from when they went on after a pause: so many of its intervals, or this time for one that
// names none.
inline constexpr int kIntervalsShown = 3;
inline constexpr std::chrono::hours kOutdatedReportShows{1};

// The share of `done` in `total`, rounded down: only what is all done is 100 %.
int percentOf(qint64 done, qint64 total);

// The most steps that a bar draws one by one: more are too narrow to tell apart.
inline constexpr int kMostDrawnSteps = 12;

// What a session's line of progress shows: its agent's own list of tasks while it works, what it
// reported, or both together. The list knows its steps, and the report the share and the time left.
// With neither, the jobs of its checks that go on: each is a step, or each stage of many.
struct ShownProgress {
    enum class Source { Tasks, Report, Both, Checks };

    Source source = Source::Tasks;
    std::optional<int> percent = {};
    bool isGuess = false;
    int done = 0;
    int total = 0;
    QString step = {};
    bool isStepReported = false; // else it is the one in progress in the list
    // The list may be out of date, or I asked something else since the report. With both it is only
    // the list, as a report that is out of date gives way to it.
    bool isOld = false;
    // Session::reportedLeft(), or else the most of its listLeft(), or its checksLeft(). From 0 down
    // it is overdue, by so much; 0 when nobody knows by how much.
    std::optional<std::chrono::seconds> left = {};
    std::optional<std::chrono::seconds> leftFrom = {}; // the least of listLeft(): "~20–60 min"
    bool isLeftAtLeast = false; // of the checks: more work may follow them
    QString leftAfter = {};     // Progress::after, when `left` is of the report
    QList<Task::Status> steps = {}; // one for each step of the list, when they are few enough
    QList<int> shares = {};         // of checks: how much of each step is done, in percent

    // The time that it should have taken is over, and it still goes on.
    bool isOverdue() const { return left && *left <= std::chrono::seconds(0); }
    bool hasReport() const { return source == Source::Report || source == Source::Both; }
    bool hasTasks() const { return source == Source::Tasks || source == Source::Both; }
    bool isOfChecks() const { return source == Source::Checks; }
    // The report's percentage and time left are as old as the report, also beside an old list.
    bool isShareOld() const { return isOld && source != Source::Both; }
    // Else it is of work that goes on, whatever the bar beside it says.
    bool isLeftOld() const { return isShareOld() && !isLeftAtLeast && !leftFrom; }
    bool isStepOld() const { return isOld && !(source == Source::Both && isStepReported); }
    // Its own figure says more than its steps do, so it has a bar over theirs. One that was
    // counted does not, unless the steps may be out of date.
    bool hasOwnShare() const
    {
        return !steps.isEmpty() && percent && (isGuess || (isOld && source == Source::Both));
    }
    // Whether its count is that of this list, so that a badge with "2/4" would only say it again.
    bool hasCountOf(const QList<Task> &tasks) const
    {
        return total > 0 && total == tasks.size() && done == completedTasks(tasks);
    }

    bool operator==(const ShownProgress &) const = default;
};

} // namespace highraven
