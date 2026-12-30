#include "collector/ForgeSession.h"

#include "protocol/PullRequestUrl.h"

#include <QUrl>

#include <algorithm>
#include <tuple>

namespace highraven
{

using namespace Qt::StringLiterals;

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

// The tag's page: its release on GitHub, the tag itself on GitLab, which has releases only for
// some. Over plain http only for a server whose API on the same host is.
QString tagPage(const ForgeEntry &entry, const TagLink &tag)
{
    const QUrl api(entry.api);
    const bool isPlain =
        api.scheme() == "http"_L1 && api.authority().compare(entry.host, Qt::CaseInsensitive) == 0;
    const QString scheme = isPlain ? u"http"_s : u"https"_s;
    const QString name = QString::fromLatin1(QUrl::toPercentEncoding(tag.name, "/"));
    const QString path = entry.kind == ForgeKind::GitLab ? u"/-/tags/"_s : u"/releases/tag/"_s;
    return scheme + u"://"_s + tag.repo + path + name;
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
    for (BranchPush push : session.pushes) {
        push.repo = forgeRepo(push.repo);
        known.pushes.append(push);
    }
    for (const Repo &repo : session.repos) {
        const auto entry = config.choose(repo.repo);
        if (!entry)
            continue;
        const QString sha = repo.headSha.toLower();
        const QString name = forgeRepo(repo.repo);
        const auto push = std::ranges::find(known.pushes, name, &BranchPush::repo);
        known.lines.append({repo.dir, repo.repo, name, repo.branch,
                            isWholeHash(sha) ? sha : QString(), *entry,
                            push == known.pushes.end() ? kNoTime : push->pushedAt});
    }
    for (const PullLink &pull : session.pulls) {
        if (const auto link = linkOf(pull.url, pull.repo, pull.number, config))
            known.links.append(*link);
    }
    for (const TagLink &tag : session.tags) {
        const auto entry = config.choose(tag.repo);
        if (!entry)
            continue;
        known.tags.append({{forgeRepo(tag.repo), tag.name},
                           tag.repo,
                           tagPage(config.entries().at(*entry), tag),
                           tag.linkedAt,
                           *entry});
    }
    known.isWaiting = !session.waitPr.isEmpty();
    known.waitSince = session.waitSince;
    if (!isAtWork(session) && session.state != SessionState::Ended &&
        session.state != SessionState::Unknown)
        known.stoppedAt = session.stateSince;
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

bool isElsewhere(const PullStatus &pull, const ForgeSession::Line &line)
{
    return pull.isOpen() && !pull.headSha.isEmpty() && !line.headSha.isEmpty() &&
           pull.headSha != line.headSha;
}

bool ForgeSession::hasUnpushed(const ForgeTables::PullKey &key, const ForgeTables &tables) const
{
    const PullStatus pull = tables.pulls.value(key).status;
    return std::ranges::any_of(lines, [&](const Line &line) {
        return isElsewhere(pull, line) && pullOf(line, tables) == key &&
               tables.commits.value({line.repo, line.headSha}).status == "not_pushed"_L1;
    });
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

QList<ForgeSession::Link> ForgeSession::openPulls(const ForgeTables &tables) const
{
    QList<Link> open;
    for (const Line &line : lines) {
        if (const auto own = pullOf(line, tables); own && tables.pulls.value(*own).status.isOpen())
            open.append({*own, line.name, {}, line.entry});
    }
    for (const Link &link : links) {
        const auto known = tables.pulls.constFind(link.pull);
        if (known == tables.pulls.constEnd() || known->status.isOpen())
            open.append(link);
    }
    return open;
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
