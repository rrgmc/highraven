#include "collector/StatusNews.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// "https://github.com/example/shop/pull/7@<commit>"
QString atItsCommit(const Session &session, const QString &url)
{
    for (const RepoStatus &repo : session.forge) {
        for (const PullStatus &pull : repo.pulls) {
            if (pull.url == url)
                return url + u'@' + pull.headSha;
        }
    }
    return url;
}

QString mergedOnes(const Session &session)
{
    QStringList urls;
    for (const RepoStatus &repo : session.forge) {
        for (const PullStatus &pull : repo.pulls) {
            if (pull.state == "merged"_L1)
                urls.append(pull.url);
        }
    }
    urls.sort();
    urls.removeDuplicates();
    return urls.join(u' ');
}

QString branchAtItsCommit(const Session &session, const QString &branch)
{
    const auto repo = std::ranges::find(session.repos, branch, &Repo::branch);
    return repo == session.repos.end() ? branch : repo->repo + u':' + branch + u'@' + repo->headSha;
}

} // namespace

const QStringList &statusNoticeKinds()
{
    static const QStringList kinds{u"pr_blocked"_s, u"ready_to_merge"_s, u"all_merged"_s,
                                   u"not_landed"_s};
    return kinds;
}

std::optional<StatusNews> statusNews(const Session &session)
{
    using Kind = SessionStatus::Kind;
    const SessionStatus &status = session.status;
    switch (status.kind) {
    case Kind::PullBlocked:
        return StatusNews{u"pr_blocked"_s,
                          atItsCommit(session, status.pull) + u' ' + toText(status.reason)};
    case Kind::ReadyToMerge:
        return StatusNews{u"ready_to_merge"_s, atItsCommit(session, status.pull)};
    case Kind::Merged:
        return StatusNews{u"all_merged"_s, mergedOnes(session)};
    case Kind::NotLanded:
        return StatusNews{u"not_landed"_s, branchAtItsCommit(session, status.branch)};
    case Kind::NeedsYou: // a wait, which has notices of its own
    case Kind::SetAside: // the same, put off
    case Kind::YourTurn:
    case Kind::Waiting:
    case Kind::Working:
    case Kind::Idle:
    case Kind::Ended:
    case Kind::Unknown:
        break;
    }
    return std::nullopt;
}

Time lastPolled(const Session &session)
{
    Time last{};
    for (const RepoStatus &repo : session.forge) {
        for (const PullStatus &pull : repo.pulls)
            last = std::max(last, pull.polledAt);
    }
    return last;
}

} // namespace highraven
