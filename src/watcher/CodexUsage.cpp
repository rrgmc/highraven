#include "watcher/CodexUsage.h"

#include "watcher/Text.h"

#include <algorithm>
#include <cmath>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The limit of the plan itself. Any other one is for the model that it names.
constexpr auto kPlan = "codex"_L1;

} // namespace

UsageAnswer codexUsageIn(const QJsonObject &result)
{
    using enum UsageReading::Trouble;
    QJsonObject all = result.value("rateLimitsByLimitId"_L1).toObject();
    if (const QJsonValue one = result.value("rateLimits"_L1); all.isEmpty() && one.isObject())
        all.insert(one["limitId"_L1].toString(kPlan), one);
    if (all.isEmpty())
        return UsageAnswer::none(Unreadable, u"account/rateLimits/read has no rateLimits"_s);
    UsageAnswer answer;
    for (auto it = all.constBegin(); it != all.constEnd(); ++it) {
        const QJsonValue group = it.value();
        QString scope;
        if (it.key() != kPlan)
            scope = cleanLine(group["limitName"_L1].toString(it.key())).left(UsageLimit::kMostText);
        for (const QLatin1StringView which : {"primary"_L1, "secondary"_L1}) {
            const QJsonValue window = group[which];
            if (!window.isObject())
                continue; // the plan has none
            UsageLimit limit;
            limit.scope = scope;
            const int minutes = window["windowDurationMins"_L1].toInt();
            if (minutes > 0 && minutes <= UsageLimit::kMostMinutes)
                limit.minutes = minutes;
            else
                limit.name = which == "primary"_L1 ? u"Primary"_s : u"Secondary"_s;
            if (const QJsonValue used = window["usedPercent"_L1]; used.isDouble())
                limit.used = std::clamp(int(std::lround(used.toDouble())), 0, 100);
            else
                answer.why = u"a limit has no usedPercent"_s;
            if (const qint64 at = window["resetsAt"_L1].toInteger(); at > 0)
                limit.resetsAt = Time(std::chrono::seconds(at));
            if (answer.limits.size() < UsageReading::kMostLimits)
                answer.limits.append(limit);
        }
    }
    return answer.limits.isEmpty() ? UsageAnswer::none(NoPlan) : answer;
}

} // namespace highraven
