#include "protocol/ForgeTrouble.h"

#include "protocol/Json.h"

namespace highraven
{

using namespace Qt::StringLiterals;

QJsonObject ForgeTrouble::toJson() const
{
    QJsonObject json;
    put(json, "host"_L1, host);
    put(json, "kind"_L1, kind);
    put(json, "owners"_L1, owners);
    put(json, "trouble"_L1, trouble);
    put(json, "until"_L1, until);
    return json;
}

ForgeTrouble ForgeTrouble::fromJson(const QJsonObject &json)
{
    ForgeTrouble trouble;
    trouble.host = json.value("host"_L1).toString();
    trouble.kind = json.value("kind"_L1).toString();
    trouble.owners = textsAt(json, "owners"_L1);
    trouble.trouble = json.value("trouble"_L1).toString();
    trouble.until = timeAt(json, "until"_L1);
    return trouble;
}

} // namespace highraven
