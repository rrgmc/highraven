#include "collector/Rules.h"

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

struct NamedRule {
    QLatin1StringView name;
    Rules::Duration Rules::*value;
};

constexpr NamedRule kRules[] = {
    {"stuck"_L1, &Rules::stuck},
    {"background_stuck"_L1, &Rules::backgroundStuck},
    {"subagent_quiet"_L1, &Rules::subagentQuiet},
    {"ci_wait"_L1, &Rules::ciWait},
    {"silent_tool"_L1, &Rules::silentTool},
    {"stale"_L1, &Rules::stale},
    {"archive_ended"_L1, &Rules::archiveEnded},
    {"archive_idle"_L1, &Rules::archiveIdle},
    {"keep_events"_L1, &Rules::keepEvents},
};

} // namespace

std::optional<std::chrono::milliseconds> durationFromText(const QString &text)
{
    if (text == "0"_L1)
        return std::chrono::milliseconds::zero();
    if (text.size() < 2)
        return std::nullopt;
    bool isNumber = false;
    const uint count = QStringView(text).chopped(1).toUInt(&isNumber);
    if (!isNumber || count > 100'000)
        return std::nullopt;
    switch (text.back().unicode()) {
    case u's':
        return std::chrono::seconds(count);
    case u'm':
        return std::chrono::minutes(count);
    case u'h':
        return std::chrono::hours(count);
    case u'd':
        return std::chrono::days(count);
    default:
        return std::nullopt;
    }
}

Rules::Duration Rules::tickInterval() const
{
    Duration interval = 30s;
    for (const Duration limit : {stuck, backgroundStuck}) {
        if (limit > 0ms)
            interval = std::min(interval, limit / 10);
    }
    return std::max<Duration>(interval, 1s);
}

std::optional<Rules> Rules::fromJson(const QJsonObject &json, QString &error)
{
    Rules rules;
    for (auto it = json.begin(); it != json.end(); ++it) {
        const auto rule = std::find_if(std::begin(kRules), std::end(kRules),
                                       [&it](const auto &known) { return known.name == it.key(); });
        if (rule == std::end(kRules)) {
            error = u"unknown rule \"%1\""_s.arg(it.key());
            return std::nullopt;
        }
        const auto value = durationFromText(it.value().toString());
        if (!value) {
            error = u"rule \"%1\" is not a text such as \"20m\", \"12h\", \"35d\" or \"0\""_s.arg(
                it.key());
            return std::nullopt;
        }
        rules.*(rule->value) = *value;
    }
    return rules;
}

} // namespace highraven
