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
    {"state"_L1, &SessionFilter::state},       {"status"_L1, &SessionFilter::status},
    {"project"_L1, &SessionFilter::project},   {"machine"_L1, &SessionFilter::machine},
    {"account"_L1, &SessionFilter::account},   {"category"_L1, &SessionFilter::category},
    {"agent"_L1, &SessionFilter::agent},       {"attention"_L1, &SessionFilter::attention},
    {"switches"_L1, &SessionFilter::switches}, {"active"_L1, &SessionFilter::active},
};

// Finished and idle read as one, so a value of either takes both.
bool matchesState(const SessionFilter::Field &field, SessionState state)
{
    if (asSeen(state) != SessionState::Idle)
        return field.matches(toText(state));
    const QStringList both{toText(SessionState::Idle), toText(SessionState::Finished)};
    const auto has = [&both](const QStringList &values) {
        return std::ranges::any_of(both, [&values](const QString &one) {
            return values.contains(one, Qt::CaseInsensitive);
        });
    };
    return !has(field.exclude) && (field.include.isEmpty() || has(field.include));
}

// Whether it lets in only what needs me, by these values of it.
bool asksOnlyFor(const SessionFilter::Field &field, const QStringList &values)
{
    return !field.include.isEmpty() &&
           std::ranges::all_of(field.include, [&values](const QString &one) {
               return values.contains(one, Qt::CaseInsensitive);
           });
}

// One that is set aside counts among those that need me where the filter asks for others too, so
// that it stays in the lists that it was in.
bool matchesStatus(const SessionFilter::Field &field, const Session &session)
{
    const SessionStatus::Kind kind = session.status.kind;
    const QString needsYou = toText(SessionStatus::Kind::NeedsYou);
    if (kind == SessionStatus::Kind::NeedsYou && session.isLeftOut() &&
        asksOnlyFor(field, {needsYou}))
        return false;
    if (field.matches(toText(kind)))
        return true;
    return kind == SessionStatus::Kind::SetAside &&
           !field.exclude.contains(toText(kind), Qt::CaseInsensitive) &&
           !asksOnlyFor(field, {needsYou}) && field.matches(needsYou);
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

bool SessionFilter::Field::matches(const QString &value) const
{
    if (exclude.contains(value, Qt::CaseInsensitive))
        return false;
    return include.isEmpty() || include.contains(value, Qt::CaseInsensitive);
}

bool SessionFilter::matches(const Session &session, SessionState asOf, Time now) const
{
    return matchesState(state, asOf) && matchesStatus(status, session) &&
           project.matches(session.project) && machine.matches(session.machine) &&
           account.matches(session.account) && category.matches(session.category.name) &&
           agent.matches(session.agent) &&
           attention.matches(session.attention ? session.attention->level : QString()) &&
           matchesSwitches(switches, session.switches) &&
           (active.isEmpty() ||
            active.matches(isActiveNow(session, now) ? QString::fromLatin1(kActiveNow)
                                                     : QString()));
}

bool SessionFilter::matches(const Session &session, Time now) const
{
    if (session.isLeftOut() &&
        asksOnlyFor(state, {toText(SessionState::NeedsInput), toText(SessionState::Error)}))
        return false;
    return matches(session, session.state, now) &&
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
            const Field asked{theirs.include, {}};
            QStringList common;
            for (const QString &value : std::as_const(mine.include)) {
                const auto known =
                    field == &SessionFilter::state ? sessionStateFromText(value) : std::nullopt;
                if (known ? matchesState(asked, *known) : asked.matches(value))
                    common << value;
            }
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
