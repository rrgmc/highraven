#include "collector/ForgeNews.h"

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr auto kFresh = 30min;

// As soon as one has, whatever the others still do.
bool hasFailed(const std::optional<Checks> &checks)
{
    return checks && checks->failed > 0;
}

// Whether what was known says enough to see a change.
template <typename Status> // PullStatus or CommitStatus
bool isComparable(const Status &before, Time now)
{
    return before.status != "no_access"_L1 && now - before.polledAt <= kFresh;
}

bool hasMerged(const PullStatus &before, const PullStatus &after)
{
    return after.status.isEmpty() && after.state == "merged"_L1 && before.state != "merged"_L1;
}

bool hasNewFailure(const PullStatus &before, const PullStatus &after)
{
    return after.status.isEmpty() && after.isOpen() && hasFailed(after.checks) &&
           !(before.headSha == after.headSha && hasFailed(before.checks));
}

} // namespace

QList<DueNotice> dueNotices(const QList<ForgeSession> &sessions, const ForgeTables &before,
                            const ForgeTables &changed, const NoticeRules &rules, Time now)
{
    QList<DueNotice> due;
    if (!rules.ciFailed && !rules.prMerged)
        return due;
    ForgeTables after = before;
    after.take(changed);
    const auto add = [&due](const QString &id, const QString &kind, const QString &subject) {
        const DueNotice notice{id, kind, subject};
        if (!due.contains(notice))
            due.append(notice);
    };
    for (const ForgeSession &session : sessions) {
        const QList<ForgeSession::Shown> shown = session.shown(after);
        for (const ForgeSession::Shown &one : shown) {
            const auto old = before.pulls.constFind(one.pull);
            const auto latest = changed.pulls.constFind(one.pull);
            if (old == before.pulls.constEnd() || latest == changed.pulls.constEnd() ||
                !isComparable(old->status, now))
                continue;
            const auto &[repo, number] = one.pull;
            if (rules.prMerged && hasMerged(old->status, latest->status))
                add(session.id, u"pr_merged"_s, u"%1#%2"_s.arg(repo).arg(number));
            if (rules.ciFailed && hasNewFailure(old->status, latest->status))
                add(session.id, u"ci_failed"_s, repo + u'@' + latest->status.headSha);
        }
        // A release's failure is the session's, also on the default branch.
        for (const ForgeSession::Tag &tag : session.tags) {
            const QString sha = after.tags.value(tag.tag).sha;
            const ForgeTables::CommitKey key{tag.tag.first, sha};
            const auto old = before.commits.constFind(key);
            const auto latest = changed.commits.constFind(key);
            if (!rules.ciFailed || sha.isEmpty() || old == before.commits.constEnd() ||
                latest == changed.commits.constEnd() || !isComparable(*old, now) ||
                !hasFailed(latest->checks) || hasFailed(old->checks))
                continue;
            add(session.id, u"ci_failed"_s, tag.tag.first + u'@' + sha);
        }
        for (const ForgeSession::Line &line : session.lines) {
            const ForgeTables::CommitKey key{line.repo, line.headSha};
            const auto old = before.commits.constFind(key);
            const auto latest = changed.commits.constFind(key);
            if (!rules.ciFailed || old == before.commits.constEnd() ||
                latest == changed.commits.constEnd() || !isComparable(*old, now) ||
                !hasFailed(latest->checks) || hasFailed(old->checks))
                continue;
            // A failure of the default branch is the branch's, not the session's.
            if (isOnDefaultBranch(line, after))
                continue;
            const auto own = session.pullOf(line, after);
            if (!own || !covers(after.pulls.value(*own).status, line))
                add(session.id, u"ci_failed"_s, line.repo + u'@' + line.headSha);
        }
    }
    return due;
}

QString waitEnd(const ForgeSession &session, const ForgeTables &tables)
{
    const auto waited = session.waitedPull(tables);
    if (!waited)
        return {};
    const auto pull = tables.pulls.constFind(*waited);
    if (pull == tables.pulls.constEnd() || !pull->status.status.isEmpty())
        return {};
    const PullStatus &status = pull->status;
    if (status.state == "merged"_L1)
        return u"merged"_s;
    // What was polled before the wait began can be what the session has mended since.
    if (status.polledAt < session.waitSince)
        return {};
    if (status.state == "closed"_L1)
        return u"closed"_s;
    // Nothing that the session armed moves it on then: it waits on me, or on the session.
    if (hasFailed(status.checks))
        return u"failed"_s;
    if (status.mergeQueue > 0)
        return {}; // a queue takes only what can be merged
    if (status.mergeable == "conflicting"_L1)
        return u"conflict"_s;
    if (status.review == "changes_requested"_L1)
        return u"changes_requested"_s;
    return {};
}

} // namespace highraven
