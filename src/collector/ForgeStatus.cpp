#include "collector/ForgeStatus.h"

#include <algorithm>
#include <tuple>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Open ones first, then the newest.
void sortPulls(QList<PullStatus> &pulls)
{
    std::ranges::stable_sort(pulls, [](const PullStatus &a, const PullStatus &b) {
        return std::tuple(a.isOpen(), a.number) > std::tuple(b.isOpen(), b.number);
    });
}

TagStatus tagStatusOf(const ForgeSession::Tag &tag, const ForgeTables &tables)
{
    TagStatus status;
    status.name = tag.tag.second;
    status.url = tag.url;
    const auto known = tables.tags.constFind(tag.tag);
    if (known == tables.tags.constEnd() || known->lookedAt < tag.linkedAt)
        return status; // not looked up since it was pushed
    status.sha = known->sha;
    status.status = known->status;
    status.polledAt = known->lookedAt;
    const auto commit = tables.commits.constFind({tag.tag.first, known->sha});
    if (!known->sha.isEmpty() && commit != tables.commits.constEnd()) {
        status.checks = commit->checks;
        status.polledAt = commit->polledAt;
    }
    return status;
}

} // namespace

QList<RepoStatus> repoStatuses(const ForgeSession &session, const ForgeTables &tables,
                               const QSet<int> &rejected)
{
    const auto troubleOf = [&](const QString &repo, int entry) {
        if (rejected.contains(entry))
            return u"token_failing"_s;
        return tables.repositories.value(repo).hasNoAccess ? u"no_access"_s : QString();
    };
    const auto statusOf = [&](const ForgeTables::PullKey &key) {
        PullStatus status = tables.pulls.value(key).status;
        // As the session has it: the UI knows its links by their address.
        const auto link = std::ranges::find(session.links, key, &ForgeSession::Link::pull);
        if (link != session.links.end())
            status.url = link->url;
        status.isUnpushed = session.hasUnpushed(key, tables);
        return status;
    };
    const QList<ForgeSession::Shown> shown = session.shown(tables);

    QList<RepoStatus> all;
    for (qsizetype i = 0; i < session.lines.size(); ++i) {
        const ForgeSession::Line &line = session.lines.at(i);
        RepoStatus status;
        status.dir = line.dir;
        status.repo = line.name;
        status.status = troubleOf(line.repo, line.entry);
        for (const ForgeSession::Shown &one : shown) {
            if (one.line == i)
                status.pulls.append(statusOf(one.pull));
        }
        sortPulls(status.pulls);
        // Not only of those at this line: two folders can be at one branch.
        const auto own = session.pullOf(line, tables);
        const bool isCovered = own && covers(tables.pulls.value(*own).status, line);
        const auto commit = tables.commits.constFind({line.repo, line.headSha});
        if (!isCovered && commit != tables.commits.constEnd()) {
            status.commit = *commit;
            status.commit->isOnDefaultBranch = isOnDefaultBranch(line, tables);
            if (status.status.isEmpty())
                status.status = commit->status;
        }
        const bool isFirst = std::ranges::none_of(
            session.lines.first(i), [&line](const auto &one) { return one.repo == line.repo; });
        if (isFirst) {
            for (const ForgeSession::Tag &tag : session.tags) {
                if (tag.tag.first == line.repo)
                    status.tags.append(tagStatusOf(tag, tables));
            }
            const QString main = tables.repositories.value(line.repo).defaultBranch;
            const auto push = std::ranges::find_if(session.pushes, [&](const BranchPush &one) {
                return one.repo == line.repo && one.branch == main;
            });
            if (push != session.pushes.end()) {
                status.pushed = *push;
                status.pushed->repo = line.name;
            }
        }
        if (!status.status.isEmpty() || !status.pulls.isEmpty() || status.commit ||
            !status.tags.isEmpty() || status.pushed)
            all.append(status);
    }

    QList<RepoStatus> others;
    for (const ForgeSession::Link &link : session.links) {
        const bool isAlone = std::ranges::any_of(
            shown, [&link](const auto &one) { return one.pull == link.pull && one.line < 0; });
        if (!isAlone)
            continue;
        auto place = std::ranges::find_if(others, [&link](const RepoStatus &status) {
            return forgeRepo(status.repo) == link.pull.first;
        });
        if (place == others.end()) {
            RepoStatus status;
            status.repo = link.name;
            status.status = troubleOf(link.pull.first, link.entry);
            others.append(status);
            place = others.end() - 1;
        }
        place->pulls.append(statusOf(link.pull));
    }
    for (const ForgeSession::Tag &tag : session.tags) {
        if (std::ranges::any_of(session.lines,
                                [&tag](const auto &line) { return line.repo == tag.tag.first; }))
            continue;
        auto place = std::ranges::find_if(others, [&tag](const RepoStatus &status) {
            return forgeRepo(status.repo) == tag.tag.first;
        });
        if (place == others.end()) {
            RepoStatus status;
            status.repo = tag.name;
            status.status = troubleOf(tag.tag.first, tag.entry);
            others.append(status);
            place = others.end() - 1;
        }
        place->tags.append(tagStatusOf(tag, tables));
    }
    for (RepoStatus &other : others)
        sortPulls(other.pulls);
    return all + others;
}

} // namespace highraven
