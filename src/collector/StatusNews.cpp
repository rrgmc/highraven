#include "collector/StatusNews.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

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

QString tagAtItsCommit(const Session &session)
{
    if (session.tags.isEmpty())
        return {};
    const TagLink &tag = session.tags.first();
    QString sha;
    for (const RepoStatus &repo : session.forge) {
        const auto status = std::ranges::find(repo.tags, tag.name, &TagStatus::name);
        if (status != repo.tags.end() && repo.repo.compare(tag.repo, Qt::CaseInsensitive) == 0)
            sha = status->sha;
    }
    return tag.repo + u':' + tag.name + u'@' + sha;
}

QString landingText(const Session &session)
{
    const BranchPush *push = lastLanding(session);
    if (!push)
        return {};
    // A quiet push does not say its commit.
    return push->repo + u':' + push->branch + u'@' +
           (push->sha.isEmpty() ? timeToText(push->pushedAt) : push->sha);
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
                                   u"tag_passed"_s, u"pushed"_s,         u"not_landed"_s};
    return kinds;
}

std::optional<StatusNews> statusNews(const Session &session)
{
    using Kind = WorkStatus::Kind;
    // While it is at work it may see to it. One that needs me has notices of its own.
    if (!session.work || !session.work->isLeft || session.isSetAside())
        return std::nullopt;
    const WorkStatus &work = *session.work;
    switch (work.kind) {
    case Kind::PullBlocked:
        return StatusNews{u"pr_blocked"_s,
                          atItsCommit(session, work.pull) + u' ' + toText(work.reason)};
    case Kind::ReadyToMerge:
        return StatusNews{u"ready_to_merge"_s, atItsCommit(session, work.pull)};
    case Kind::Merged:
        return StatusNews{u"all_merged"_s, mergedOnes(session)};
    case Kind::TagPassed:
        return StatusNews{u"tag_passed"_s, tagAtItsCommit(session)};
    case Kind::Pushed:
        return StatusNews{u"pushed"_s, landingText(session)};
    case Kind::NotLanded:
        return StatusNews{u"not_landed"_s, branchAtItsCommit(session, work.branch)};
    case Kind::Unknown:
        break;
    }
    return std::nullopt;
}

bool hadLandedBeforeItsEnd(const Session &session, Time knownSince)
{
    using Kind = WorkStatus::Kind;
    if (session.state != SessionState::Ended || !session.work)
        return false;
    if (session.work->kind == Kind::Pushed)
        return true; // only the session itself pushes
    if (session.work->kind == Kind::TagPassed)
        return knownSince < session.stateSince;
    if (session.work->kind != Kind::Merged)
        return false;
    for (const RepoStatus &repo : session.forge) {
        for (const PullStatus &pull : repo.pulls) {
            // One whose time is not known was merged no later than it was found.
            const Time merged = isSet(pull.mergedAt) ? pull.mergedAt : pull.mergeSeenAt;
            if (pull.state == "merged"_L1 && merged > session.stateSince)
                return false;
        }
    }
    return true;
}

Time lastPolled(const Session &session)
{
    Time last{};
    for (const RepoStatus &repo : session.forge) {
        for (const PullStatus &pull : repo.pulls)
            last = std::max(last, pull.polledAt);
        for (const TagStatus &tag : repo.tags)
            last = std::max(last, tag.polledAt);
    }
    return last;
}

} // namespace highraven
