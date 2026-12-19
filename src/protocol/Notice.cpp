#include "protocol/Notice.h"

#include "protocol/Json.h"

namespace highraven
{

using namespace Qt::StringLiterals;

QJsonObject Notice::toJson() const
{
    QJsonObject json{
        {"id"_L1, id}, {"kind"_L1, kind}, {"time"_L1, timeToText(time)}, {"session"_L1, sessionId}};
    put(json, "title"_L1, title);
    put(json, "project"_L1, project);
    put(json, "machine"_L1, machine);
    put(json, "question"_L1, question);
    put(json, "wait_event_id"_L1, waitEventId);
    put(json, "claim"_L1, mustClaim);
    return json;
}

Notice Notice::fromJson(const QJsonObject &json)
{
    Notice notice;
    notice.id = json.value("id"_L1).toInteger();
    notice.kind = json.value("kind"_L1).toString();
    notice.time = timeAt(json, "time"_L1);
    notice.sessionId = json.value("session"_L1).toString();
    notice.title = json.value("title"_L1).toString();
    notice.project = json.value("project"_L1).toString();
    notice.machine = json.value("machine"_L1).toString();
    notice.question = json.value("question"_L1).toString();
    notice.waitEventId = json.value("wait_event_id"_L1).toString();
    notice.mustClaim = json.value("claim"_L1).toBool();
    return notice;
}

} // namespace highraven
