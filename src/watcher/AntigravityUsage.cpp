#include "watcher/AntigravityUsage.h"

#include "protocol/Json.h"
#include "watcher/AgentProgram.h"
#include "watcher/AntigravityHooks.h"
#include "watcher/Text.h"

#include <QJsonDocument>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// "weekly", "5h": how long it is, or 0 for a word that is not known.
int minutesOf(const QString &window)
{
    if (window == "daily"_L1)
        return 24 * 60;
    if (window == "weekly"_L1)
        return 7 * 24 * 60;
    static const QRegularExpression form(
        QRegularExpression::anchoredPattern(u"(\\d{1,3})([mhd])"_s));
    const QRegularExpressionMatch match = form.match(window);
    const QString unit = match.captured(2);
    const int minutes =
        match.captured(1).toInt() * (unit == "d"_L1 ? 24 * 60 : unit == "h"_L1 ? 60 : 1);
    return minutes <= UsageLimit::kMostMinutes ? minutes : 0;
}

} // namespace

std::optional<ChildCommand> antigravityUsageCommand(const UsageCall &call, QString *error)
{
    const QString program = findProgram(
        antigravityNames(), antigravityPlaces(call.environment), call.environment);
    if (program.isEmpty()) {
        *error = u"agy was not found"_s;
        return std::nullopt;
    }
    auto command = programCommand(program, {u"usage"_s, u"--json"_s}, call.environment, error);
    if (!command)
        return std::nullopt;
    command->environment = call.environment;
    command->limit = 20s;
    command->outputLimit = 256 * 1024;
    return command;
}

UsageAnswer antigravityUsageIn(const QByteArray &output)
{
    using enum UsageReading::Trouble;
    const QJsonObject json = QJsonDocument::fromJson(output).object();
    const QJsonValue groups = json["command"_L1]["data"_L1]["groups"_L1];
    if (json["command"_L1]["name"_L1] != "usage"_L1 || !groups.isArray())
        return UsageAnswer::none(Unreadable, u"agy usage has no groups"_s);
    UsageAnswer answer;
    const QJsonArray all = groups.toArray();
    for (const QJsonValue &group : all) {
        const QString scope =
            cleanLine(group["name"_L1].toString()).left(UsageLimit::kMostText).trimmed();
        const QJsonArray buckets = group["buckets"_L1].toArray();
        for (const QJsonValue &bucket : buckets) {
            UsageLimit limit;
            limit.scope = scope;
            const QString window = bucket["window"_L1].toString();
            limit.minutes = minutesOf(window);
            if (limit.minutes == 0) {
                limit.name = cleanLine(window).left(UsageLimit::kMostText);
                if (limit.name.isEmpty()) {
                    answer.why = u"a bucket of agy usage has no window"_s;
                    continue;
                }
            }
            const double left = bucket["remaining_fraction"_L1].toDouble(-1);
            if (left >= 0 && left <= 1)
                limit.used = std::clamp(int(std::lround((1 - left) * 100)), 0, 100);
            else
                answer.why = u"a bucket of agy usage has no remaining_fraction"_s;
            // While nothing is used it is only the time of the call and the limit's length.
            if (left < 1)
                limit.resetsAt = timeAt(bucket.toObject(), "reset_time"_L1);
            if (answer.limits.size() < UsageReading::kMostLimits)
                answer.limits.append(limit);
        }
    }
    if (!answer.limits.isEmpty())
        return answer;
    return UsageAnswer::none(answer.why.isEmpty() ? NoPlan : Unreadable, answer.why);
}

} // namespace highraven
