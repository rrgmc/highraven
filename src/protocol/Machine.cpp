#include "protocol/Machine.h"

#include "protocol/Json.h"

namespace highraven
{

using namespace Qt::StringLiterals;

QJsonObject Machine::toJson() const
{
    QJsonObject json{{"id"_L1, id}, {"name"_L1, name}};
    put(json, "local"_L1, isLocal);
    put(json, "you"_L1, isAsking);
    put(json, "paired_at"_L1, pairedAt);
    put(json, "last_heard"_L1, lastHeard);
    put(json, "secondary"_L1, secondary);
    put(json, "step_down"_L1, stepDown);
    put(json, "took_place_at"_L1, tookPlaceAt);
    put(json, "from"_L1, from);
    return json;
}

Machine Machine::fromJson(const QJsonObject &json)
{
    Machine machine;
    machine.id = json.value("id"_L1).toInteger();
    machine.name = json.value("name"_L1).toString();
    machine.isLocal = json.value("local"_L1).toBool();
    machine.isAsking = json.value("you"_L1).toBool();
    machine.pairedAt = timeAt(json, "paired_at"_L1);
    machine.lastHeard = timeAt(json, "last_heard"_L1);
    machine.secondary = json.value("secondary"_L1).toString();
    machine.stepDown = json.value("step_down"_L1).toString();
    machine.tookPlaceAt = timeAt(json, "took_place_at"_L1);
    machine.from = json.value("from"_L1).toString();
    return machine;
}

QJsonObject PairingState::toJson() const
{
    QJsonObject json{{"open"_L1, isOpen}};
    if (isOpen)
        json.insert("seconds_left"_L1, secondsLeft);
    put(json, "why_closed"_L1, whyClosed);
    if (!request.id.isEmpty()) {
        QJsonObject asking{{"id"_L1, request.id},
                           {"machine"_L1, request.machine},
                           {"number"_L1, request.number},
                           {"allowed"_L1, request.isAllowed}};
        put(asking, "secondary"_L1, request.asksSecondary);
        json.insert("request"_L1, asking);
    }
    return json;
}

PairingState PairingState::fromJson(const QJsonObject &json)
{
    PairingState state;
    state.isOpen = json.value("open"_L1).toBool();
    state.secondsLeft = json.value("seconds_left"_L1).toInt();
    state.whyClosed = json.value("why_closed"_L1).toString();
    const QJsonValue request = json.value("request"_L1);
    state.request = {request["id"_L1].toString(), request["machine"_L1].toString(),
                     request["number"_L1].toString(), request["allowed"_L1].toBool(),
                     request["secondary"_L1].toBool()};
    return state;
}

} // namespace highraven
