#include "protocol/Usage.h"

#include "protocol/Json.h"
#include "protocol/Names.h"
#include "protocol/Text.h"

#include <cmath>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMaxId = 200;
constexpr qsizetype kMaxPlace = 1000;

constexpr NameOf<UsageReading::Trouble> kTroubles[] = {
    {UsageReading::Trouble::NoPlan, "no_plan"_L1},
    {UsageReading::Trouble::Unreadable, "unreadable"_L1},
    {UsageReading::Trouble::NoAnswer, "no_answer"_L1},
};

// A whole number between the two, or nothing.
std::optional<int> wholeNumber(const QJsonValue &value, int least, int most)
{
    const double number = value.toDouble(-1);
    if (!value.isDouble() || number < least || number > most || std::floor(number) != number)
        return std::nullopt;
    return static_cast<int>(number);
}

// `text` as it is kept, or nothing when it is no text or longer than that.
std::optional<QString> shortText(const QJsonObject &json, QLatin1StringView key, qsizetype most)
{
    const QJsonValue value = json.value(key);
    if (value.isUndefined())
        return QString();
    const QString text = cleanLine(value.toString(), most + 1);
    if (!value.isString() || text.size() > most)
        return std::nullopt;
    return text;
}

std::optional<UsageLimit> checkedLimit(const QJsonObject &json, QString &error)
{
    const auto fail = [&error](const QString &why) {
        error = why;
        return std::nullopt;
    };
    UsageLimit limit;
    const auto name = shortText(json, "name"_L1, UsageLimit::kMostText);
    const auto scope = shortText(json, "scope"_L1, UsageLimit::kMostText);
    if (!name || !scope) {
        return fail(u"\"name\" or \"scope\" is not a text of at most %1 characters"_s.arg(
            UsageLimit::kMostText));
    }
    limit.scope = *scope;
    if (json.contains("minutes"_L1)) {
        const auto minutes = wholeNumber(json.value("minutes"_L1), 1, UsageLimit::kMostMinutes);
        if (!minutes)
            return fail(u"\"minutes\" is not from 1 to %1"_s.arg(UsageLimit::kMostMinutes));
        limit.minutes = *minutes;
    } else if (name->isEmpty()) {
        return fail(u"a limit has neither \"minutes\" nor \"name\""_s);
    } else {
        limit.name = *name;
    }
    if (json.contains("used"_L1)) {
        limit.used = wholeNumber(json.value("used"_L1), 0, 100);
        if (!limit.used)
            return fail(u"\"used\" is not a whole number from 0 to 100"_s);
    }
    limit.resetsAt = timeAt(json, "resets_at"_L1);
    if (json.contains("resets_at"_L1) && !isSet(limit.resetsAt))
        return fail(u"\"resets_at\" is not a time"_s);
    return limit;
}

} // namespace

UsageLimit::Shown UsageLimit::shownAt(Time now) const
{
    if (isSet(resetsAt) && resetsAt <= now)
        return Shown::StartedAgain;
    return used ? Shown::Used : Shown::Unknown;
}

QJsonObject UsageLimit::toJson() const
{
    QJsonObject json;
    if (minutes > 0)
        json.insert("minutes"_L1, minutes);
    else
        put(json, "name"_L1, name);
    put(json, "scope"_L1, scope);
    if (used)
        json.insert("used"_L1, *used); // 0 says something here
    put(json, "resets_at"_L1, resetsAt);
    return json;
}

QJsonObject UsageReading::toJson() const
{
    QJsonObject json;
    put(json, "agent"_L1, agent);
    put(json, "account_id"_L1, accountId);
    put(json, "account_place"_L1, accountPlace);
    put(json, "machine"_L1, machine);
    put(json, "taken_at"_L1, takenAt);
    if (trouble == Trouble::None)
        json.insert("limits"_L1, toJsonArray(limits));
    else
        put(json, "trouble"_L1, nameOf(kTroubles, trouble));
    return json;
}

std::optional<UsageReading> UsageReading::checked(const QJsonObject &json, QString &error)
{
    const auto fail = [&error](const QString &why) {
        error = why;
        return std::nullopt;
    };
    UsageReading reading;
    const auto agent = shortText(json, "agent"_L1, UsageLimit::kMostText);
    const auto account = shortText(json, "account_id"_L1, kMaxId);
    if (!agent || agent->isEmpty() || !account || account->isEmpty())
        return fail(u"\"agent\" or \"account_id\" is missing or too long"_s);
    reading.agent = *agent;
    reading.accountId = *account;
    reading.accountPlace = cleanName(json.value("account_place"_L1).toString(), kMaxPlace);
    reading.takenAt = timeAt(json, "taken_at"_L1);
    if (!isSet(reading.takenAt))
        return fail(u"\"taken_at\" is not a time"_s);
    if (json.contains("trouble"_L1)) {
        reading.trouble = valueOf(kTroubles, json.value("trouble"_L1).toString())
                              .value_or(Trouble::NoAnswer);
        return reading;
    }
    const QJsonArray limits = json.value("limits"_L1).toArray();
    if (limits.isEmpty() || limits.size() > kMostLimits)
        return fail(u"\"limits\" does not have from 1 to %1 of them"_s.arg(kMostLimits));
    for (const auto &value : limits) {
        const auto limit = checkedLimit(value.toObject(), error);
        if (!limit)
            return std::nullopt;
        reading.limits.append(*limit);
    }
    return reading;
}

UsageReading UsageReading::fromJson(const QJsonObject &json)
{
    UsageReading reading;
    reading.agent = json.value("agent"_L1).toString();
    reading.accountId = json.value("account_id"_L1).toString();
    reading.accountPlace = json.value("account_place"_L1).toString();
    reading.machine = json.value("machine"_L1).toString();
    reading.takenAt = timeAt(json, "taken_at"_L1);
    if (const QString trouble = json.value("trouble"_L1).toString(); !trouble.isEmpty()) {
        reading.trouble = valueOf(kTroubles, trouble).value_or(Trouble::NoAnswer);
        return reading;
    }
    const QJsonArray limits = json.value("limits"_L1).toArray();
    QString error;
    for (const auto &value : limits) {
        if (const auto limit = checkedLimit(value.toObject(), error);
            limit && reading.limits.size() < kMostLimits)
            reading.limits.append(*limit);
    }
    if (reading.limits.isEmpty())
        reading.trouble = Trouble::NoAnswer;
    return reading;
}

} // namespace highraven
