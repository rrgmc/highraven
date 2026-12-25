#include "notices/ShownNotice.h"

#include "protocol/Notice.h"
#include "protocol/NoticeMatter.h"

namespace highraven
{

using namespace Qt::StringLiterals;

ShownNotice ShownNotice::of(const Notice &notice, const QString &collector, const QString &name)
{
    return {.name = name,
            .id = notice.id,
            .collector = collector,
            .sessionId = notice.sessionId,
            .kind = notice.kind,
            .wasTrue = false};
}

bool ShownNotice::isAboutSameAs(const ShownNotice &other) const
{
    return !sessionId.isEmpty() && sessionId == other.sessionId && isSameMatter(kind, other.kind);
}

bool ShownNotice::isSettled(const Session *session) const
{
    return isMatterSettled(kind, session);
}

QJsonObject ShownNotice::toJson() const
{
    return {{"name"_L1, name},         {"id"_L1, id},     {"collector"_L1, collector},
            {"session"_L1, sessionId}, {"kind"_L1, kind}, {"was_true"_L1, wasTrue}};
}

ShownNotice ShownNotice::fromJson(const QJsonObject &json)
{
    return {.name = json.value("name"_L1).toString(),
            .id = json.value("id"_L1).toInteger(),
            .collector = json.value("collector"_L1).toString(),
            .sessionId = json.value("session"_L1).toString(),
            .kind = json.value("kind"_L1).toString(),
            .wasTrue = json.value("was_true"_L1).toBool()};
}

} // namespace highraven
