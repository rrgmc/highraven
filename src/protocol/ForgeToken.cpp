#include "protocol/ForgeToken.h"

#include "protocol/Json.h"

namespace highraven
{

using namespace Qt::StringLiterals;

QJsonObject ForgeToken::toJson() const
{
    QJsonObject json;
    put(json, "id"_L1, id);
    put(json, "host"_L1, host);
    put(json, "kind"_L1, kind);
    put(json, "api"_L1, api);
    put(json, "owners"_L1, owners);
    put(json, "state"_L1, state);
    put(json, "until"_L1, until);
    return json;
}

ForgeToken ForgeToken::fromJson(const QJsonObject &json)
{
    ForgeToken token;
    token.id = json.value("id"_L1).toString();
    token.host = json.value("host"_L1).toString();
    token.kind = json.value("kind"_L1).toString();
    token.api = json.value("api"_L1).toString();
    token.owners = textsAt(json, "owners"_L1);
    token.state = json.value("state"_L1).toString();
    token.until = timeAt(json, "until"_L1);
    return token;
}

} // namespace highraven
