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
constexpr auto kDefaultBranch = 24h;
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
    return isActive(pull.checks) ||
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
    // `waitSince` is set when a session waits on it.
    void addPull(const ForgeTables::PullKey &key, const QString &name, int entry, Time waitSince);
    std::chrono::milliseconds interval(int entry, bool isActive) const
    {
        return isActive && !m_low.contains(entry) ? std::chrono::milliseconds(kActive)
                                                  : std::chrono::milliseconds(kQuiet);
    }

    const ForgeTables &m_tables;
    const QSet<int> &m_low;
    const Time m_now;
    std::map<QString, Place> m_places; // by ForgeWork::key
};

void Planner::add(const ForgeSession &session)
{
    const auto waited = session.waitedPull(m_tables);
    const auto waitSince = [&](const ForgeTables::PullKey &key) {
        return waited == key ? session.waitSince : kNoTime;
    };
    for (const ForgeSession::Line &line : session.lines) {
        const auto own = session.pullOf(line, m_tables);
        addLine(line, own);
        if (own)
            addPull(*own, line.name, line.entry, waitSince(*own));
    }
    for (const ForgeSession::Link &link : session.links)
        addPull(link.pull, link.name, link.entry, waitSince(link.pull));
    if (const auto &named = session.namedWait)
        addPull(named->pull, named->name, named->entry, session.waitSince);
}

void Planner::addPull(const ForgeTables::PullKey &key, const QString &name, int entry,
                      Time waitSince)
{
    Time since{};
    if (const auto pull = m_tables.pulls.constFind(key); pull != m_tables.pulls.constEnd()) {
        const PullStatus &status = pull->status;
        since = status.polledAt;
        // One that was merged or closed is left alone, unless a session waits on it since: it can
        // have been opened again.
        const bool isWaitedFor = isSet(waitSince) && status.isOpen();
        if (pull->isSettled
                ? !(isSet(waitSince) && since < waitSince)
                : !isDue(since, interval(entry, isWaitedFor || isMoving(status)), m_now))
            return;
    }
    const QString id = u"%1#%2"_s.arg(key.first).arg(key.second);
    Place place;
    place.entry = entry;
    place.work = {id, key.first, {}, since};
    place.work.item.path = pathOf(name);
    place.work.item.number = key.second;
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
        if (!isKnown ||
            isDue(commit->polledAt, interval(line.entry, isActive(commit->checks)), m_now)) {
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
