#include "protocol/Failure.h"

#include "protocol/Json.h"
#include "protocol/Text.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMaxReason = 40;

} // namespace

QJsonObject Failure::toJson() const
{
    QJsonObject json;
    put(json, "reason"_L1, reason);
    put(json, "limit"_L1, limit);
    put(json, "until"_L1, until);
    return json;
}

Failure Failure::fromJson(const QJsonObject &json)
{
    Failure failure;
    failure.reason = cleanName(json.value("reason"_L1).toString(), kMaxReason);
    if (failure.reason == QLatin1String(kFailureLimit)) {
        failure.limit = cleanName(json.value("limit"_L1).toString(), kMaxReason);
        failure.until = timeAt(json, "until"_L1);
    }
    return failure;
}

} // namespace highraven
