#include "protocol/BranchPush.h"

#include "protocol/Json.h"
#include "protocol/TagLink.h"

#include <QRegularExpression>

namespace highraven
{

using namespace Qt::StringLiterals;

QJsonObject BranchPush::toJson() const
{
    QJsonObject json{{"repo"_L1, repo}, {"branch"_L1, branch}};
    put(json, "sha"_L1, sha);
    put(json, "pushed_at"_L1, pushedAt);
    return json;
}

std::optional<BranchPush> BranchPush::fromJson(const QJsonObject &json)
{
    static const QRegularExpression hash(u"^[0-9a-f]{4,64}$"_s);
    BranchPush push{json.value("repo"_L1).toString().trimmed(),
                    json.value("branch"_L1).toString().trimmed(), json.value("sha"_L1).toString(),
                    timeAt(json, "pushed_at"_L1)};
    if (!isRepoName(push.repo) || !isTagName(push.branch))
        return std::nullopt;
    if (!hash.match(push.sha).hasMatch())
        push.sha.clear();
    return push;
}

} // namespace highraven
