#include "protocol/NoticeRules.h"

#include "protocol/Rules.h"
#include "protocol/WorkStatus.h"

#include <QJsonObject>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

struct NamedKind {
    QLatin1StringView name; // Notice::kind
    bool NoticeRules::*value;
};

constexpr auto kGuess = "may_need_input"_L1;
// An agent often goes on by itself right after its turn, also after a merge.
constexpr auto kSettled = std::chrono::seconds(15);

constexpr NamedKind kKinds[] = {
    {"needs_input"_L1, &NoticeRules::needsInput},
    {kGuess, &NoticeRules::mayNeedInput},
    {"error"_L1, &NoticeRules::error},
    {"stuck"_L1, &NoticeRules::stuck},
    {"ci_failed"_L1, &NoticeRules::ciFailed},
    {"pr_merged"_L1, &NoticeRules::prMerged},
    {"pr_blocked"_L1, &NoticeRules::prBlocked},
    {"ready_to_merge"_L1, &NoticeRules::readyToMerge},
    {"all_merged"_L1, &NoticeRules::allMerged},
    {"tag_passed"_L1, &NoticeRules::tagPassed},
    {"pushed"_L1, &NoticeRules::pushed},
    {"not_landed"_L1, &NoticeRules::notLanded},
};

struct NamedTime {
    QLatin1StringView name;
    std::chrono::milliseconds NoticeRules::*value;
};

constexpr NamedTime kTimes[] = {
    {"after"_L1, &NoticeRules::after},
    {"can_wait_after"_L1, &NoticeRules::canWaitAfter},
    {"may_need_input_after"_L1, &NoticeRules::mayNeedInputAfter},
    {"away_after"_L1, &NoticeRules::awayAfter},
};

QLatin1StringView nameOf(NoticeRules::Computers computers)
{
    return computers == NoticeRules::Computers::All ? "all"_L1 : "in_use"_L1;
}

QLatin1StringView nameOf(NoticeRules::Phones phones)
{
    return phones == NoticeRules::Phones::Away ? "away"_L1 : "always"_L1;
}

const NamedKind *kindOf(QStringView name)
{
    const auto kind = std::find_if(std::begin(kKinds), std::end(kKinds),
                                   [name](const NamedKind &known) { return known.name == name; });
    return kind == std::end(kKinds) ? nullptr : kind;
}

} // namespace

bool NoticeRules::isOn(QStringView kind) const
{
    const NamedKind *known = kindOf(kind);
    return known && this->*(known->value) && (kind != kGuess || needsInput);
}

std::chrono::milliseconds NoticeRules::afterFor(QStringView kind, bool canWait) const
{
    if (kind == kGuess)
        return mayNeedInputAfter;
    if (kind == "not_landed"_L1)
        return std::max<std::chrono::milliseconds>(after, kNotLandedAfter);
    if (kind == "turn_finished"_L1 || kind == "pr_blocked"_L1 || kind == "ready_to_merge"_L1 ||
        kind == "all_merged"_L1 || kind == "tag_passed"_L1 || kind == "pushed"_L1)
        return std::max<std::chrono::milliseconds>(after, kSettled);
    return canWait ? std::max(after, canWaitAfter) : after;
}

std::optional<NoticeRules> NoticeRules::fromJson(const QJsonValue &json, QString &error,
                                                 Rules::Unknown unknown)
{
    NoticeRules rules;
    if (json.isUndefined())
        return rules;
    if (!json.isObject()) {
        error = u"\"notify\" is not an object such as {\"error\": true, \"after\": \"2m\"}"_s;
        return std::nullopt;
    }
    const QJsonObject object = json.toObject();
    for (auto it = object.begin(); it != object.end(); ++it) {
        const auto time =
            std::find_if(std::begin(kTimes), std::end(kTimes),
                         [&it](const NamedTime &known) { return it.key() == known.name; });
        if (time != std::end(kTimes)) {
            const auto after = durationFromText(it.value().toString());
            if (!after) {
                error =
                    u"\"%1\" in \"notify\" is not a text such as \"90s\", \"2m\" or \"0\""_s.arg(
                        it.key());
                return std::nullopt;
            }
            rules.*(time->value) = *after;
            continue;
        }
        if (it.key() == "computers"_L1) {
            const QString computers = it.value().toString();
            if (computers != "in_use"_L1 && computers != "all"_L1) {
                error = u"\"computers\" in \"notify\" is not \"in_use\" or \"all\""_s;
                return std::nullopt;
            }
            rules.computers = computers == "all"_L1 ? Computers::All : Computers::InUse;
            continue;
        }
        if (it.key() == "phones"_L1) {
            const QString phones = it.value().toString();
            if (phones != "always"_L1 && phones != "away"_L1) {
                error = u"\"phones\" in \"notify\" is not \"always\" or \"away\""_s;
                return std::nullopt;
            }
            rules.phones = phones == "away"_L1 ? Phones::Away : Phones::Always;
            continue;
        }
        const NamedKind *kind = kindOf(it.key());
        if (!kind && unknown == Rules::Unknown::Skip)
            continue;
        if (!kind) {
            error = u"unknown notice \"%1\" in \"notify\""_s.arg(it.key());
            return std::nullopt;
        }
        if (!it.value().isBool()) {
            error = u"\"%1\" in \"notify\" is not true or false"_s.arg(it.key());
            return std::nullopt;
        }
        rules.*(kind->value) = it.value().toBool();
    }
    if (rules.phones == Phones::Away && rules.computers == Computers::All) {
        error = u"\"phones\" in \"notify\" cannot be \"away\" while \"computers\" is \"all\": the "
                "computers say when they were used only with \"in_use\""_s;
        return std::nullopt;
    }
    return rules;
}

QJsonObject NoticeRules::toJson() const
{
    QJsonObject json;
    for (const NamedKind &kind : kKinds)
        json.insert(kind.name, this->*(kind.value));
    for (const NamedTime &time : kTimes)
        json.insert(time.name, durationToText(this->*(time.value)));
    json.insert("computers"_L1, nameOf(computers));
    json.insert("phones"_L1, nameOf(phones));
    return json;
}

void NoticeRules::writeChanges(const NoticeRules &before, QJsonObject &json) const
{
    for (const NamedKind &kind : kKinds) {
        if (this->*(kind.value) != before.*(kind.value))
            json.insert(kind.name, this->*(kind.value));
    }
    for (const NamedTime &time : kTimes) {
        if (this->*(time.value) != before.*(time.value))
            json.insert(time.name, durationToText(this->*(time.value)));
    }
    if (computers != before.computers)
        json.insert("computers"_L1, nameOf(computers));
    if (phones != before.phones)
        json.insert("phones"_L1, nameOf(phones));
}

} // namespace highraven
