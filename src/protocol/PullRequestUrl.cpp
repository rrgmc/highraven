#include "protocol/PullRequestUrl.h"

#include <QRegularExpression>

namespace highraven
{

std::optional<PullRequestUrl> PullRequestUrl::parse(const QString &url)
{
    constexpr qsizetype kMaxUrl = 500;
    constexpr qsizetype kMaxRepo = 300;
    // NAME is a part of the path: never "." or ".." or "-" alone.
    static const QRegularExpression pattern(
        QStringLiteral("^https?://"
                       "([A-Za-z0-9.-]+(?::[0-9]{1,5})?)/"
                       "(?:(NAME/NAME)/pull|(NAME(?:/NAME)+)/-/merge_requests)/"
                       "([1-9][0-9]{0,8})$")
            .replace(QLatin1String("NAME"), QLatin1String("(?!(?:\\.\\.?|-)/)[A-Za-z0-9._-]+")));
    if (url.size() > kMaxUrl)
        return std::nullopt;
    const QRegularExpressionMatch match = pattern.match(url);
    // "$" also matches before a line break at the end.
    if (!match.hasMatch() || match.capturedLength() != url.size())
        return std::nullopt;
    const QString path = match.hasCaptured(2) ? match.captured(2) : match.captured(3);
    const QString repo = match.captured(1).toLower() + QLatin1Char('/') + path;
    if (repo.size() > kMaxRepo)
        return std::nullopt;
    return PullRequestUrl{url, repo, match.captured(4).toInt()};
}

} // namespace highraven
