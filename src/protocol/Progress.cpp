#include "protocol/Progress.h"

#include "protocol/Json.h"
#include "protocol/Text.h"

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

// 0 for one that cannot be.
int seconds(const QJsonObject &json, QLatin1StringView key)
{
    const int value = json.value(key).toInt();
    return value > 0 && value <= kMaxReportSeconds ? value : 0;
}

} // namespace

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
    put(json, "every_seconds"_L1, qint64(everySeconds));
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
    progress.etaSeconds = seconds(json, "eta_seconds"_L1);
    progress.everySeconds = seconds(json, "every_seconds"_L1);
    progress.goal = line(json, "goal"_L1);
    progress.now = line(json, "now"_L1);
    progress.next = line(json, "next"_L1);
    progress.steps = tasksFromJson(json.value("steps"_L1).toArray());
    return progress.isEmpty() ? std::nullopt : std::optional(progress);
}

int percentOf(qint64 done, qint64 total)
{
    return total <= 0 ? 0 : int(std::clamp<qint64>(done, 0, total) * 100 / total);
}

} // namespace highraven
