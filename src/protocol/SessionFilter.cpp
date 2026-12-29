#include "protocol/SessionFilter.h"

#include "protocol/Json.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

struct NamedField {
    QLatin1StringView key;
    SessionFilter::Field SessionFilter::*field;
};

constexpr NamedField kFields[] = {
    {"status"_L1, &SessionFilter::status},       {"project"_L1, &SessionFilter::project},
    {"machine"_L1, &SessionFilter::machine},     {"account"_L1, &SessionFilter::account},
    {"category"_L1, &SessionFilter::category},   {"agent"_L1, &SessionFilter::agent},
    {"attention"_L1, &SessionFilter::attention}, {"switches"_L1, &SessionFilter::switches},
    {"active"_L1, &SessionFilter::active},
};

const QStringList &needsMe()
{
    static const QStringList kinds{toText(SessionStatus::Kind::NeedsYou),
                                   QString::fromLatin1(kNeedsApproval),
                                   toText(SessionStatus::Kind::Failed)};
    return kinds;
}

bool hasAny(const QStringList &values, const QStringList &names)
{
    return std::ranges::any_of(names, [&values](const QString &name) {
        return values.contains(name, Qt::CaseInsensitive);
    });
}

// The values that both ask for. One that asks for approvals asks for a part of what the other does
// with "needs_you".
QStringList inBoth(const QStringList &one, const QStringList &other)
{
    const QStringList approval{QString::fromLatin1(kNeedsApproval)};
    const QStringList whole{toText(SessionStatus::Kind::NeedsYou)};
    QStringList common;
    for (const QString &value : one) {
        if (other.contains(value, Qt::CaseInsensitive))
            common << value;
    }
    if (!hasAny(common, approval) && ((hasAny(one, approval) && hasAny(other, whole)) ||
                                      (hasAny(other, approval) && hasAny(one, whole))))
        common << approval;
    return common;
}

bool asksOnlyForMe(const SessionFilter::Field &field)
{
    return !field.include.isEmpty() && std::ranges::all_of(field.include, [](const QString &one) {
        return needsMe().contains(one, Qt::CaseInsensitive);
    });
}

// One that is set aside counts among those that need me where the filter asks for others too, so
// that it stays in the lists that it was in.
bool matchesStatus(const SessionFilter::Field &field, const Session &session)
{
    const QString kind = toText(session.status.kind);
    const bool isOnlyForMe = asksOnlyForMe(field);
    if (isOnlyForMe && session.isLeftOut() && needsMe().contains(kind))
        return false;
    if (field.matchesAny(namesOf({session.status.kind, session.needsApproval()})))
        return true;
    return session.isSetAside() && !field.exclude.contains(kind, Qt::CaseInsensitive) &&
           !isOnlyForMe && field.matchesAny(namesOf(statusThen(session)));
}

// The same for a status that it had once.
bool matchesStatusThen(const SessionFilter::Field &field, const Session &session,
                       const StatusThen &then)
{
    const QStringList names = namesOf(then);
    const QString aside = toText(SessionStatus::Kind::SetAside);
    if (session.isSetAside()) {
        if (field.exclude.contains(aside, Qt::CaseInsensitive))
            return false;
        if (field.include.contains(aside, Qt::CaseInsensitive))
            return !hasAny(field.exclude, names);
    }
    return field.matchesAny(names);
}

bool matchesSwitches(const SessionFilter::Field &field, const QStringList &switches)
{
    const auto isOn = [&switches](const QString &one) {
        return switches.contains(one, Qt::CaseInsensitive);
    };
    return std::ranges::none_of(field.exclude, isOn) &&
           (field.include.isEmpty() || std::ranges::any_of(field.include, isOn));
}

} // namespace

bool SessionFilter::Field::matchesAny(const QStringList &names) const
{
    return !hasAny(exclude, names) && (include.isEmpty() || hasAny(include, names));
}

bool SessionFilter::matchesRest(const Session &session, Time now) const
{
    return project.matches(session.project) && machine.matches(session.machine) &&
           account.matches(session.account) && category.matches(session.category.name) &&
           agent.matches(session.agent) &&
           attention.matches(session.attention ? session.attention->level : QString()) &&
           matchesSwitches(switches, session.switches) &&
           (active.isEmpty() ||
            active.matches(isActiveNow(session, now) ? QString::fromLatin1(kActiveNow)
                                                     : QString()));
}

bool SessionFilter::matches(const Session &session, const StatusThen &asOf, Time now) const
{
    return matchesStatusThen(status, session, asOf) && matchesRest(session, now);
}

bool SessionFilter::matches(const Session &session, Time now) const
{
    return matchesStatus(status, session) && matchesRest(session, now) &&
           (maxAge.count() == 0 || now - session.lastEventAt <= maxAge);
}

SessionFilter SessionFilter::narrowedBy(const SessionFilter &other) const
{
    SessionFilter both = *this;
    for (const auto &[key, field] : kFields) {
        Field &mine = both.*field;
        const Field &theirs = other.*field;
        if (mine.include.isEmpty()) {
            mine.include = theirs.include;
        } else if (!theirs.include.isEmpty()) {
            const QStringList common = inBoth(mine.include, theirs.include);
            // An empty list would let everything in. An exclusion wins, so this lets in nothing.
            if (common.isEmpty())
                mine.exclude += mine.include;
            else
                mine.include = common;
        }
        mine.exclude += theirs.exclude;
        mine.exclude.removeDuplicates();
    }
    if (maxAge.count() == 0 || (other.maxAge.count() > 0 && other.maxAge < maxAge))
        both.maxAge = other.maxAge;
    return both;
}

QJsonObject SessionFilter::toJson() const
{
    QJsonObject json;
    for (const auto &[key, field] : kFields) {
        const Field &values = this->*field;
        if (values.isEmpty())
            continue;
        QJsonObject object;
        put(object, "include"_L1, values.include);
        put(object, "exclude"_L1, values.exclude);
        json.insert(key, object);
    }
    put(json, "max_age_seconds"_L1, qint64(maxAge.count()));
    return json;
}

SessionFilter SessionFilter::fromJson(const QJsonObject &json)
{
    SessionFilter filter;
    for (const auto &[key, field] : kFields) {
        const QJsonObject object = json.value(key).toObject();
        filter.*field = {textsAt(object, "include"_L1), textsAt(object, "exclude"_L1)};
    }
    filter.maxAge =
        std::chrono::seconds(qMax<qint64>(0, json.value("max_age_seconds"_L1).toInteger()));
    return filter;
}

} // namespace highraven
