#include "collector/ForgeSession.h"

#include "protocol/PullRequestUrl.h"

#include <algorithm>
#include <tuple>

namespace highraven
{

namespace
{

bool isWholeHash(const QString &text)
{
    return (text.size() == 40 || text.size() == 64) && std::ranges::all_of(text, [](QChar c) {
               return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f');
           });
}

std::optional<ForgeSession::Link> linkOf(const QString &url, const QString &repo, int number,
                                         const ForgeConfig &config)
{
    const auto entry = config.choose(repo);
    if (!entry || number <= 0)
        return std::nullopt;
    return ForgeSession::Link{{forgeRepo(repo), number}, repo, url, *entry};
}

} // namespace

QString forgeRepo(const QString &name)
{
    return name.toLower();
}

ForgeSession ForgeSession::of(const Session &session, const ForgeConfig &config)
{
    ForgeSession known;
    known.id = session.id;
    for (const Repo &repo : session.repos) {
        const auto entry = config.choose(repo.repo);
        if (!entry)
            continue;
        const QString sha = repo.headSha.toLower();
        known.lines.append({repo.dir, repo.repo, forgeRepo(repo.repo), repo.branch,
                            isWholeHash(sha) ? sha : QString(), *entry});
    }
    for (const PullLink &pull : session.pulls) {
        if (const auto link = linkOf(pull.url, pull.repo, pull.number, config))
            known.links.append(*link);
    }
    known.isWaiting = !session.waitPr.isEmpty();
    known.waitSince = session.waitSince;
    if (const auto named = PullRequestUrl::parse(session.waitPr))
        known.namedWait = linkOf(named->url, named->repo, named->number, config);
    // One that names a pull request without a token for it is not any other.
    if (session.waitPr != kWaitOnCi && !known.namedWait)
        known.isWaiting = false;
    return known;
}

bool isOnDefaultBranch(const ForgeSession::Line &line, const ForgeTables &tables)
{
    const auto repository = tables.repositories.constFind(line.repo);
    return !line.branch.isEmpty() && repository != tables.repositories.constEnd() &&
           line.branch == repository->defaultBranch;
}

bool covers(const PullStatus &pull, const ForgeSession::Line &line)
{
    return pull.isOpen() || line.headSha.isEmpty() || pull.headSha == line.headSha;
}

std::optional<ForgeTables::PullKey> ForgeSession::pullOf(const Line &line,
                                                         const ForgeTables &tables) const
{
    if (line.branch.isEmpty() || isOnDefaultBranch(line, tables))
        return std::nullopt;
    std::optional<ForgeTables::PullKey> best;
    bool isBestOpen = false;
    const auto consider = [&](const ForgeTables::PullKey &key, bool needsBranch) {
        const auto pull = tables.pulls.constFind(key);
        if (pull == tables.pulls.constEnd() ||
            (needsBranch && pull->status.headBranch != line.branch))
            return;
        const bool isOpen = pull->status.isOpen();
        if (!best || std::tuple(isOpen, key.second) > std::tuple(isBestOpen, best->second)) {
            best = key;
            isBestOpen = isOpen;
        }
    };
    for (const Link &link : links) {
        if (link.pull.first == line.repo)
            consider(link.pull, true);
    }
    if (const auto branch = tables.branches.constFind({line.repo, line.branch});
        branch != tables.branches.constEnd() && branch->number > 0)
        consider({line.repo, branch->number}, false);
    return best;
}

QList<ForgeSession::Shown> ForgeSession::shown(const ForgeTables &tables) const
{
    QList<Shown> all;
    const auto isPlaced = [&all](const ForgeTables::PullKey &key) {
        return std::ranges::any_of(all, [&key](const Shown &one) { return one.pull == key; });
    };
    for (qsizetype i = 0; i < lines.size(); ++i) {
        if (const auto own = pullOf(lines.at(i), tables); own && !isPlaced(*own))
            all.append({*own, i});
    }
    for (const Link &link : links) {
        const auto pull = tables.pulls.constFind(link.pull);
        if (pull == tables.pulls.constEnd() || isPlaced(link.pull))
            continue;
        qsizetype place = -1;
        for (qsizetype i = 0; i < lines.size(); ++i) {
            if (lines.at(i).repo != link.pull.first)
                continue;
            if (lines.at(i).branch == pull->status.headBranch) {
                place = i;
                break;
            }
            if (place < 0)
                place = i;
        }
        all.append({link.pull, place});
    }
    return all;
}

std::optional<ForgeTables::PullKey> ForgeSession::waitedPull(const ForgeTables &tables) const
{
    if (!isWaiting)
        return std::nullopt;
    if (namedWait)
        return namedWait->pull;
    std::optional<ForgeTables::PullKey> only;
    for (const Line &line : lines) {
        const auto own = pullOf(line, tables);
        if (own && only && *own != *only)
            return std::nullopt;
        if (own)
            only = own;
    }
    return only;
}

} // namespace highraven
