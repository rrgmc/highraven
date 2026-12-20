#include "collector/NoticeRules.h"

#include "collector/Rules.h"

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
// Work often rests for a while before it goes on.
constexpr auto kNotLandedAfter = std::chrono::minutes(30);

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
    {"not_landed"_L1, &NoticeRules::notLanded},
};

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

std::chrono::milliseconds NoticeRules::afterFor(QStringView kind) const
{
    if (kind == "not_landed"_L1)
        return std::max<std::chrono::milliseconds>(after, kNotLandedAfter);
    return kind == kGuess ? mayNeedInputAfter : after;
}

std::optional<NoticeRules> NoticeRules::fromJson(const QJsonValue &json, QString &error)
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
        if (it.key() == "after"_L1 || it.key() == "may_need_input_after"_L1) {
            const auto after = durationFromText(it.value().toString());
            if (!after) {
                error =
                    u"\"%1\" in \"notify\" is not a text such as \"90s\", \"2m\" or \"0\""_s.arg(
                        it.key());
                return std::nullopt;
            }
            (it.key() == "after"_L1 ? rules.after : rules.mayNeedInputAfter) = *after;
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
        const NamedKind *kind = kindOf(it.key());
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
    return rules;
}

void NoticeRules::writeChanges(const NoticeRules &before, QJsonObject &json) const
{
    for (const NamedKind &kind : kKinds) {
        if (this->*(kind.value) != before.*(kind.value))
            json.insert(kind.name, this->*(kind.value));
    }
    if (after != before.after)
        json.insert("after"_L1, durationToText(after));
    if (mayNeedInputAfter != before.mayNeedInputAfter)
        json.insert("may_need_input_after"_L1, durationToText(mayNeedInputAfter));
    if (computers != before.computers)
        json.insert("computers"_L1, computers == Computers::All ? "all"_L1 : "in_use"_L1);
}

QList<Wait> openWaits(const Session &session, const QString &stateEventId)
{
    QList<Wait> waits;
    const auto since = [&session](Time time) { return session.id + u'@' + timeToText(time); };
    if (session.state == SessionState::NeedsInput || session.state == SessionState::Error) {
        waits.append({session.state == SessionState::Error ? u"error"_s
                      : session.mayNeedInput()             ? QString(kGuess)
                                                           : u"needs_input"_s,
                      stateEventId.isEmpty() ? since(session.stateSince) : stateEventId,
                      session.stateSince});
    }
    if (session.stuck)
        waits.append({u"stuck"_s, u"stuck:"_s + since(session.lastEventAt), session.lastEventAt});
    return waits;
}

} // namespace highraven
