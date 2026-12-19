#pragma once

#include <QString>

#include <optional>

namespace highraven
{

// The address of a pull request, https://<host>/<owner>/<repository>/pull/<n>, or of a GitLab merge
// request, https://<host>/<group>/…/<project>/-/merge_requests/<n>. Over plain http too, for a
// server of one's own.
struct PullRequestUrl {
    QString url;
    QString repo; // "github.com/example/shop"; the host in lower case
    int number = 0;

    // Nothing for any other address: a page below the pull request, a query, or odd characters.
    static std::optional<PullRequestUrl> parse(const QString &url);
};

} // namespace highraven
