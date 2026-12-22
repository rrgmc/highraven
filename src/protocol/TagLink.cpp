#include "protocol/TagLink.h"

#include "protocol/Json.h"

#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMaxTagName = 100;
constexpr qsizetype kMaxRepoName = 300;

} // namespace

bool isTagName(const QString &name)
{
    static const QRegularExpression allowed(u"^[A-Za-z0-9._+/-]+$"_s);
    return !name.isEmpty() && name.size() <= kMaxTagName && allowed.match(name).hasMatch() &&
           !name.startsWith(u'-') && !name.startsWith(u'.') && !name.startsWith(u'/') &&
           !name.endsWith(u'/') && !name.endsWith(u'.') && !name.endsWith(".lock"_L1) &&
           !name.contains(".."_L1) && !name.contains("//"_L1) && !name.contains("/."_L1);
}

bool isRepoName(const QString &repo)
{
    static const QRegularExpression pattern(
        u"^[A-Za-z0-9.-]+(?::[0-9]+)?(?:/[A-Za-z0-9_.-]+){2,}$"_s);
    if (repo.size() > kMaxRepoName || !pattern.match(repo).hasMatch())
        return false;
    const QStringList parts = repo.split(u'/');
    return std::none_of(parts.begin() + 1, parts.end(),
                        [](const QString &part) { return part == "."_L1 || part == ".."_L1; });
}

bool isTagPage(const QString &url)
{
    const QUrl link(url, QUrl::StrictMode);
    return link.isValid() && (link.scheme() == "https"_L1 || link.scheme() == "http"_L1) &&
           !link.host().isEmpty() && link.userInfo().isEmpty() && !link.hasQuery() &&
           !link.hasFragment();
}

QJsonObject TagLink::toJson() const
{
    QJsonObject json{{"repo"_L1, repo}, {"name"_L1, name}};
    put(json, "linked_at"_L1, linkedAt);
    return json;
}

std::optional<TagLink> TagLink::fromJson(const QJsonObject &json)
{
    TagLink tag{json.value("repo"_L1).toString().trimmed(),
                json.value("name"_L1).toString().trimmed(), timeAt(json, "linked_at"_L1)};
    if (!isRepoName(tag.repo) || !isTagName(tag.name))
        return std::nullopt;
    return tag;
}

} // namespace highraven
