#include "protocol/Progress.h"

#include "protocol/Json.h"
#include "protocol/Text.h"

#include <QJsonArray>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kMaxCount = 1'000'000;

QString line(const QJsonObject &json, QLatin1StringView key)
{
    return cleanLine(json.value(key).toString(), kMaxTask);
}

} // namespace

int reportSeconds(const QJsonObject &json, QLatin1StringView key)
{
    const int value = json.value(key).toInt();
    return value > 0 && value <= kMaxReportSeconds ? value : 0;
}

QString Progress::current() const
{
    if (!now.isEmpty())
        return now;
    if (const Task *step = currentTask(steps))
        return step->text;
    return next.isEmpty() ? goal : next;
}

bool Progress::isEmpty() const
{
    return !percent && total == 0 && etaSeconds == 0 && goal.isEmpty() && now.isEmpty() &&
           next.isEmpty() && steps.isEmpty();
}

QJsonObject Progress::toJson() const
{
    QJsonObject json;
    if (percent)
        json.insert("percent"_L1, *percent);
    put(json, "guess"_L1, isGuess);
    if (total > 0) {
        json.insert("done"_L1, done);
        json.insert("total"_L1, total);
    }
    put(json, "eta_seconds"_L1, qint64(etaSeconds));
    put(json, "after"_L1, after);
    put(json, "every_seconds"_L1, qint64(everySeconds));
    put(json, "until"_L1, until);
    put(json, "goal"_L1, goal);
    put(json, "now"_L1, now);
    put(json, "next"_L1, next);
    if (!steps.isEmpty())
        json.insert("steps"_L1, toJsonArray(steps));
    return json;
}

std::optional<Progress> Progress::fromJson(const QJsonObject &json)
{
    Progress progress;
    if (const QJsonValue percent = json.value("percent"_L1); percent.isDouble()) {
        progress.percent = std::clamp(percent.toInt(), 0, 100);
        progress.isGuess = json.value("guess"_L1).toBool();
    }
    progress.total = std::clamp(json.value("total"_L1).toInt(), 0, kMaxCount);
    progress.done = std::clamp(json.value("done"_L1).toInt(), 0, progress.total);
    progress.etaSeconds = reportSeconds(json, "eta_seconds"_L1);
    if (progress.etaSeconds > 0)
        progress.after = line(json, "after"_L1);
    progress.everySeconds = reportSeconds(json, "every_seconds"_L1);
    if (progress.everySeconds > 0)
        progress.until = timeAt(json, "until"_L1);
    progress.goal = line(json, "goal"_L1);
    progress.now = line(json, "now"_L1);
    progress.next = line(json, "next"_L1);
    progress.steps = tasksFromJson(json.value("steps"_L1).toArray());
    return progress.isEmpty() ? std::nullopt : std::optional(progress);
}

std::optional<ReportSchedule> scheduleAfter(Time at, int everySeconds, Time until, Time now)
{
    const std::chrono::seconds every(everySeconds);
    // One can come late, as when a turn goes on. Once one was left out, no other may come.
    if (everySeconds <= 0 || !isSet(at) || now >= at + 2 * every || (isSet(until) && now >= until))
        return std::nullopt;
    ReportSchedule schedule;
    if (isSet(until))
        schedule.ends = until;
    if (!isSet(until) || at + every <= until)
        schedule.due = at + every;
    return schedule;
}

QJsonObject ResumedReports::toJson() const
{
    QJsonObject json{{"of"_L1, areSummaries ? "summary"_L1 : "progress"_L1},
                     {"every_seconds"_L1, everySeconds}};
    put(json, "until"_L1, until);
    return json;
}

std::optional<ResumedReports> ResumedReports::fromJson(const QJsonObject &json)
{
    const QString of = json.value("of"_L1).toString();
    const ResumedReports resumed{.areSummaries = of == "summary"_L1,
                                 .everySeconds = reportSeconds(json, "every_seconds"_L1),
                                 .until = timeAt(json, "until"_L1)};
    if (resumed.everySeconds == 0 || (!resumed.areSummaries && of != "progress"_L1))
        return std::nullopt;
    return resumed;
}

QJsonValue ResumedReports::listToJson(const QList<ResumedReports> &list)
{
    if (list.size() == 1)
        return list.first().toJson();
    QJsonArray array;
    for (const ResumedReports &one : list)
        array.append(one.toJson());
    return array;
}

QList<ResumedReports> ResumedReports::listFromJson(const QJsonValue &json)
{
    const QJsonArray array = json.isArray() ? json.toArray() : QJsonArray{json};
    QList<ResumedReports> list;
    for (const QJsonValue &value : array) {
        const auto one = fromJson(value.toObject());
        const auto isSameKind = [&one](const ResumedReports &other) {
            return other.areSummaries == one->areSummaries;
        };
        if (one && std::ranges::none_of(list, isSameKind))
            list.append(*one);
    }
    return list;
}

int percentOf(qint64 done, qint64 total)
{
    return total <= 0 ? 0 : int(std::clamp<qint64>(done, 0, total) * 100 / total);
}

} // namespace highraven
