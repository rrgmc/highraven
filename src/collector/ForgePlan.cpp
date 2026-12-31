#include "collector/ForgePlan.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr auto kActive = 1min; // something goes on there
constexpr auto kQuiet = 5min;
constexpr auto kLongOver = 15min; // see ForgeSession::isLongOver
constexpr auto kDefaultBranch = 24h;
// A tag is polled for so long after it was pushed, and as often as an active one while it is
// young, since its runs can take a while to start.
constexpr auto kTagFor = 6h;
constexpr auto kYoungTag = 15min;
// The ticks are never exactly on time.
constexpr auto kSlack = 1s;

bool isDue(Time last, std::chrono::milliseconds every, Time now)
{
    return now - last >= every - kSlack;
}

bool isActive(const std::optional<Checks> &checks)
{
    return checks && checks->running + checks->queued > 0;
}

// Whether the forge is about to change it by itself. In a merge queue other checks run than the
// pull request's own, which have all passed.
bool isMoving(const PullStatus &pull)
{
    return isActive(pull.checks) || pull.mayGetChecks() ||
           (pull.isOpen() && (pull.mergeQueue > 0 || pull.mergeable == "unknown"_L1));
}

// "github.com/Example/Shop" without its host.
QString pathOf(const QString &name)
{
    return name.sliced(name.indexOf(u'/') + 1);
}

class Planner
{
public:
    Planner(const ForgeTables &tables, const QSet<int> &low, Time now)
        : m_tables(tables), m_low(low), m_now(now)
    {
    }

    void add(const ForgeSession &session);
    std::map<int, QList<ForgeWork>> take(const QHash<QString, Time> &tried);

private:
    struct Place { // of a piece of work
        int entry = 0;
        ForgeWork work;
    };

    void addLine(const ForgeSession::Line &line, const std::optional<ForgeTables::PullKey> &own);
    void addTag(const ForgeSession::Tag &tag);
    void addCommit(const QString &repo, const QString &name, const QString &sha, int entry,
                   Time since);
    // `waitSince` is set when a session waits on it, `stoppedAt` when the session has stopped.
    // `mayBePushed` when one at work has commits for it that are not pushed yet.
    void addPull(const ForgeTables::PullKey &key, const QString &name, int entry, Time waitSince,
                 Time stoppedAt, bool mayBePushed = false);
    // `since` is when it was last asked about.
    void askPull(const ForgeTables::PullKey &key, const QString &name, int entry, Time since,
                 bool wantsSteps = false);
    std::chrono::milliseconds interval(int entry, bool isActive) const
    {
        return isActive && !m_low.contains(entry) ? std::chrono::milliseconds(kActive)
                                                  : std::chrono::milliseconds(kQuiet);
    }

    // The steps of its checks, while they go on and there is enough of the quota.
    bool wantsStepsOf(const QString &repo, const QString &sha, int entry) const
    {
        const auto commit = m_tables.commits.constFind({repo, sha});
        return commit != m_tables.commits.constEnd() && isActive(commit->checks) &&
               !m_low.contains(entry);
    }

    const ForgeTables &m_tables;
    const QSet<int> &m_low;
    const Time m_now;
    std::map<QString, Place> m_places; // by ForgeWork::key
};

void Planner::add(const ForgeSession &session)
{
    if (session.isLongOver) {
        for (const ForgeSession::Link &open : session.openPulls(m_tables)) {
            const Time last = m_tables.pulls.value(open.pull).status.polledAt;
            if (isDue(last, kLongOver, m_now))
                askPull(open.pull, open.name, open.entry, last);
        }
        return;
    }
    const auto waited = session.waitedPull(m_tables);
    const auto waitSince = [&](const ForgeTables::PullKey &key) {
        return waited == key ? session.waitSince : kNoTime;
    };
    const Time stoppedAt = session.stoppedAt;
    for (const ForgeSession::Line &line : session.lines) {
        const auto own = session.pullOf(line, m_tables);
        addLine(line, own);
        if (own)
            addPull(*own, line.name, line.entry, waitSince(*own), stoppedAt,
                    !isSet(stoppedAt) && session.hasUnpushed(*own, m_tables));
    }
    for (const ForgeSession::Link &link : session.links)
        addPull(link.pull, link.name, link.entry, waitSince(link.pull), stoppedAt);
    if (const auto &named = session.namedWait)
        addPull(named->pull, named->name, named->entry, session.waitSince, stoppedAt);
    for (const ForgeSession::Tag &tag : session.tags)
        addTag(tag);
}

void Planner::addTag(const ForgeSession::Tag &tag)
{
    if (m_now - tag.linkedAt > kTagFor)
        return; // what it set off is long over
    const bool isYoung = m_now - tag.linkedAt < kYoungTag;
    const auto &[repo, name] = tag.tag;
    const auto known = m_tables.tags.constFind(tag.tag);
    const bool isLooked = known != m_tables.tags.constEnd() && !(known->lookedAt < tag.linkedAt);
    if (!isLooked || known->sha.isEmpty()) {
        // Not looked up since it was pushed, or the forge had none then.
        if (isLooked && !isDue(known->lookedAt, interval(tag.entry, isYoung), m_now))
            return;
        Place place;
        place.entry = tag.entry;
        place.work = {
            u"%1 tag %2"_s.arg(repo, name), repo, {}, isLooked ? known->lookedAt : kNoTime};
        place.work.item.path = pathOf(tag.name);
        place.work.item.tag = name;
        m_places.try_emplace(place.work.key, place);
        return;
    }
    const auto commit = m_tables.commits.constFind({repo, known->sha});
    if (commit != m_tables.commits.constEnd()) {
        const bool isStarting = isYoung && (!commit->checks || commit->checks->total == 0);
        if (!isDue(commit->polledAt, interval(tag.entry, isStarting || isActive(commit->checks)),
                   m_now))
            return;
    }
    addCommit(repo, tag.name, known->sha, tag.entry,
              commit != m_tables.commits.constEnd() ? commit->polledAt : kNoTime);
}

// The checks of a commit that no line asks for already.
void Planner::addCommit(const QString &repo, const QString &name, const QString &sha, int entry,
                        Time since)
{
    const bool isAsked = std::ranges::any_of(m_places, [&](const auto &place) {
        const ForgeWork &work = place.second.work;
        return work.repo == repo && work.item.wantsCommit && work.item.headSha == sha;
    });
    if (isAsked)
        return;
    Place place;
    place.entry = entry;
    place.work = {u"%1@%2"_s.arg(repo, sha), repo, {}, since};
    place.work.item.path = pathOf(name);
    place.work.item.wantsCommit = true;
    place.work.item.headSha = sha;
    place.work.item.wantsSteps = wantsStepsOf(repo, sha, entry);
    m_places.try_emplace(place.work.key, place);
}

void Planner::addPull(const ForgeTables::PullKey &key, const QString &name, int entry,
                      Time waitSince, Time stoppedAt, bool mayBePushed)
{
    Time since{};
    bool wantsSteps = false;
    if (const auto pull = m_tables.pulls.constFind(key); pull != m_tables.pulls.constEnd()) {
        const PullStatus &status = pull->status;
        since = status.polledAt;
        wantsSteps = status.isOpen() && (isActive(status.checks) || status.mayGetChecks());
        // One that was merged or closed is left alone, unless a session waits on it since: it can
        // have been opened again.
        const bool isWaitedFor = isSet(waitSince) && status.isOpen();
        // The session that stopped may have mended it with its last push.
        const bool isAfterStop = isSet(stoppedAt) && status.isOpen() && since < stoppedAt;
        if (pull->isSettled
                ? !(isSet(waitSince) && since < waitSince)
                : !isAfterStop &&
                      !isDue(since, interval(entry, isWaitedFor || mayBePushed || isMoving(status)),
                             m_now))
            return;
    }
    askPull(key, name, entry, since, wantsSteps && !m_low.contains(entry));
}

void Planner::askPull(const ForgeTables::PullKey &key, const QString &name, int entry, Time since,
                      bool wantsSteps)
{
    const QString id = u"%1#%2"_s.arg(key.first).arg(key.second);
    Place place;
    place.entry = entry;
    place.work = {id, key.first, {}, since};
    place.work.item.path = pathOf(name);
    place.work.item.number = key.second;
    place.work.item.wantsSteps = wantsSteps;
    m_places.try_emplace(id, place);
}

void Planner::addLine(const ForgeSession::Line &line,
                      const std::optional<ForgeTables::PullKey> &own)
{
    const ForgeTables::Repository repository = m_tables.repositories.value(line.repo);
    const PullStatus pull = own ? m_tables.pulls.value(*own).status : PullStatus();
    const bool isCovered = own && covers(pull, line);

    ForgeItem item;
    Time since = m_now;
    const bool isFound = own && pull.isOpen() && pull.headSha == line.headSha;
    if (!line.branch.isEmpty() && !isOnDefaultBranch(line, m_tables) && !isFound) {
        const auto branch = m_tables.branches.constFind({line.repo, line.branch});
        // At once for a new head commit, and from time to time while there is no pull request.
        const bool isKnown =
            branch != m_tables.branches.constEnd() && branch->headSha == line.headSha;
        if (!isKnown || (!isCovered && isDue(branch->lookedAt, kQuiet, m_now))) {
            item.wantsPull = true;
            since = std::min(since, isKnown ? branch->lookedAt : kNoTime);
        }
    }
    if (!isCovered && !line.headSha.isEmpty()) {
        const auto commit = m_tables.commits.constFind({line.repo, line.headSha});
        const bool isKnown = commit != m_tables.commits.constEnd();
        // What the forge did not have can have come with a push since.
        const bool isPushed =
            isKnown && !commit->status.isEmpty() && commit->polledAt <= line.pushedAt;
        if (!isKnown || isPushed ||
            isDue(commit->polledAt, interval(line.entry, isActive(commit->checks)), m_now)) {
            item.wantsCommit = true;
            item.wantsSteps = wantsStepsOf(line.repo, line.headSha, line.entry);
            since = std::min(since, isKnown ? commit->polledAt : kNoTime);
        }
    } else if (own && isElsewhere(pull, line)) {
        // Only whether it is pushed, which stays so once it is.
        const auto commit = m_tables.commits.constFind({line.repo, line.headSha});
        const bool isKnown = commit != m_tables.commits.constEnd();
        if (!isKnown || (!commit->status.isEmpty() && isDue(commit->polledAt, kQuiet, m_now))) {
            item.wantsCommit = true;
            since = std::min(since, isKnown ? commit->polledAt : kNoTime);
        }
    }
    if (!line.branch.isEmpty() &&
        (repository.hasNoAccess ? isDue(repository.polledAt, kQuiet, m_now)
                                : isDue(repository.defaultAt, kDefaultBranch, m_now))) {
        item.wantsDefaultBranch = true;
        since = std::min(since, repository.defaultAt);
    }
    if (!item.wantsPull && !item.wantsCommit && !item.wantsDefaultBranch)
        return;

    item.path = pathOf(line.name);
    item.branch = line.branch;
    item.headSha = line.headSha;
    const QString id = u"%1:%2@%3"_s.arg(line.repo, line.branch, line.headSha);
    Place place;
    place.entry = line.entry;
    place.work = {id, line.repo, item, since};
    const auto [known, isNew] = m_places.try_emplace(id, place);
    if (!isNew) {
        // Another session at the same commit, which may know of a pull request that this one does
        // not.
        ForgeItem &other = known->second.work.item;
        other.wantsPull = other.wantsPull || item.wantsPull;
        other.wantsCommit = other.wantsCommit || item.wantsCommit;
        other.wantsSteps = other.wantsSteps || item.wantsSteps;
        known->second.work.since = std::min(known->second.work.since, since);
    }
}

std::map<int, QList<ForgeWork>> Planner::take(const QHash<QString, Time> &tried)
{
    std::map<int, QList<ForgeWork>> due;
    for (const auto &[key, place] : m_places) {
        ForgeWork work = place.work;
        work.since = std::max(work.since, tried.value(key, kNoTime));
        due[place.entry].append(work);
    }
    // Stable: those that waited as long keep the order of their names.
    for (auto &[entry, work] : due)
        std::ranges::stable_sort(work, {}, &ForgeWork::since);
    return due;
}

} // namespace

std::map<int, QList<ForgeWork>> dueWork(const QList<ForgeSession> &sessions,
                                        const ForgeTables &tables, const QSet<int> &low,
                                        const QHash<QString, Time> &tried, Time now)
{
    Planner planner(tables, low, now);
    for (const ForgeSession &session : sessions)
        planner.add(session);
    return planner.take(tried);
}

} // namespace highraven
