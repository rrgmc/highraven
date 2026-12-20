#include "protocol/SessionFilter.h"

#include "protocol/Json.h"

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
    {"state"_L1, &SessionFilter::state},     {"status"_L1, &SessionFilter::status},
    {"project"_L1, &SessionFilter::project}, {"machine"_L1, &SessionFilter::machine},
    {"account"_L1, &SessionFilter::account}, {"category"_L1, &SessionFilter::category},
    {"agent"_L1, &SessionFilter::agent},
};

} // namespace

bool SessionFilter::Field::matches(const QString &value) const
{
    if (exclude.contains(value, Qt::CaseInsensitive))
        return false;
    return include.isEmpty() || include.contains(value, Qt::CaseInsensitive);
}

bool SessionFilter::matches(const Session &session, SessionState asOf) const
{
    return state.matches(toText(asOf)) && status.matches(toText(session.status.kind)) &&
           project.matches(session.project) && machine.matches(session.machine) &&
           account.matches(session.account) && category.matches(session.category.name) &&
           agent.matches(session.agent);
}

bool SessionFilter::matches(const Session &session, Time now) const
{
    return matches(session, session.state) &&
           (maxAge.count() == 0 || now - session.lastEventAt <= maxAge);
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
