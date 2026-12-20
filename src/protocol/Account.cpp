#include "protocol/Account.h"

#include "protocol/Json.h"

namespace highraven
{

using namespace Qt::StringLiterals;

QJsonObject Account::Place::toJson() const
{
    return {{"machine"_L1, machine}, {"place"_L1, place}};
}

Account::Place Account::Place::fromJson(const QJsonObject &json)
{
    return {json.value("machine"_L1).toString(), json.value("place"_L1).toString()};
}

QJsonObject Account::toJson() const
{
    QJsonObject json{{"id"_L1, id}, {"agent"_L1, agent}, {"places"_L1, toJsonArray(places)}};
    put(json, "name"_L1, name);
    return json;
}

Account Account::fromJson(const QJsonObject &json)
{
    return {json.value("id"_L1).toString(), json.value("agent"_L1).toString(),
            json.value("name"_L1).toString(),
            fromJsonArray<Place>(json.value("places"_L1).toArray())};
}

} // namespace highraven
