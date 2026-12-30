#include "protocol/Rules.h"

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
    {"pr_after_work"_L1, &Rules::prAfterWork},
    {"new_badge"_L1, &Rules::newBadge},
    {"stale"_L1, &Rules::stale},
    {"archive_ended"_L1, &Rules::archiveEnded},
    {"archive_idle"_L1, &Rules::archiveIdle},
    {"keep_events"_L1, &Rules::keepEvents},
    {"keep_sessions"_L1, &Rules::keepSessions},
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

QString durationToText(std::chrono::milliseconds duration)
{
    if (duration == 0ms)
        return u"0"_s;
    struct Unit {
        std::chrono::milliseconds length;
        char16_t letter;
    };
    for (const Unit &unit : {Unit{24h, u'd'}, Unit{1h, u'h'}, Unit{1min, u'm'}}) {
        if (duration % unit.length == 0ms)
            return QString::number(duration / unit.length) + unit.letter;
    }
    return QString::number(duration / 1s) + u's';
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

Rules::Duration Rules::sessionsKeptFor() const
{
    if (keepSessions <= 0ms || keepEvents <= 0ms)
        return 0ms;
    return std::max(keepSessions, keepEvents);
}

std::optional<Rules> Rules::fromJson(const QJsonObject &json, QString &error, Unknown unknown)
{
    Rules rules;
    for (auto it = json.begin(); it != json.end(); ++it) {
        const auto rule = std::find_if(std::begin(kRules), std::end(kRules),
                                       [&it](const auto &known) { return known.name == it.key(); });
        if (rule == std::end(kRules) && unknown == Unknown::Skip)
            continue;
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

QJsonObject Rules::toJson() const
{
    QJsonObject json;
    for (const NamedRule &rule : kRules)
        json.insert(rule.name, durationToText(this->*(rule.value)));
    return json;
}

void Rules::writeChanges(const Rules &before, QJsonObject &json) const
{
    for (const NamedRule &rule : kRules) {
        if (this->*(rule.value) != before.*(rule.value))
            json.insert(rule.name, durationToText(this->*(rule.value)));
    }
}

} // namespace highraven
