#include "ui/rows/SessionParts.h"

#include "protocol/NoticeText.h"
#include "protocol/PullRequestUrl.h"
#include "ui/data/Texts.h"

#include <QHash>
#include <QLocale>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <numeric>
#include <utility>
#include <variant>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// A line of the list: one of the session's repositories, with what the forges say of it, or pull
// requests of another repository. Or several branches of one repository that say nothing else.
struct RepoLine {
    QString name; // "shop"
    QString toolTip;
    QString branch;
    QList<PullStatus> pulls;
    const RepoStatus *status = nullptr;
    bool isActive = false;   // the session works in it
    bool hasProblem = false; // one of its pull requests, or a check of its branch or a tag
    bool isStartingPoint = false;
    bool isChanged = false;         // since the last prompt
    Time changedAt{};               // when the session last edited or committed there
    QString whyFaded{};             // empty for one that the session is busy with
    QString repo{};                 // "github.com/example/shop"
    std::vector<RepoLine> folded{}; // the branches that share this line, at least two
    bool hasOthersAbove = false;    // of folded ones: a branch of the repository has its own line
};

// The main checkout, while the session works in a worktree of the same repository: it is only where
// the work starts from.
bool isStartingPoint(const Session &session, qsizetype index)
{
    const Repo &repo = session.repos.at(index);
    if (repo.isWorktree || repo.repo.isEmpty())
        return false;
    for (qsizetype i = 0; i < session.repos.size(); ++i) {
        const Repo &other = session.repos.at(i);
        if (other.isWorktree && other.repo == repo.repo && isWorkedIn(session, i))
            return true;
    }
    return false;
}

bool isActive(const Session &session, qsizetype index)
{
    return isWorkedIn(session, index) && !isStartingPoint(session, index);
}

bool isRunning(const std::optional<Checks> &checks)
{
    return checks && checks->running + checks->queued > 0;
}

// Merged or closed. One that no forge told of can be open.
bool isOver(const PullStatus &pull)
{
    return pull.state == "merged"_L1 || pull.state == "closed"_L1;
}

// How long a list shows a pull request after the session last linked it, or a session that goes on
// for weeks fills its row with them. An open one stays, and so does one whose link has no time.
constexpr auto kShowOver = std::chrono::hours(24);
constexpr auto kShowUnknown = std::chrono::days(3); // no forge told of it: it can be open

bool isOldNews(const PullStatus &pull, const Session &session, Time now)
{
    if (pull.isOpen())
        return false;
    const auto link = std::ranges::find(session.pulls, pull.url, &PullLink::url);
    return link != session.pulls.end() && isSet(link->linkedAt) &&
           now - link->linkedAt >= (isOver(pull) ? kShowOver : kShowUnknown);
}

// A tag whose checks run is a release that goes on.
bool hasLivePull(const RepoLine &line)
{
    return std::ranges::any_of(line.pulls, [](const PullStatus &pull) { return !isOver(pull); }) ||
           (line.status && std::ranges::any_of(line.status->tags, [](const TagStatus &tag) {
                return isRunning(tag.checks);
            }));
}

bool hasFailed(const std::optional<Checks> &checks)
{
    return checks && checks->failed > 0;
}

// What hinders an open one.
bool isProblem(const PullStatus &pull)
{
    return pull.isOpen() && (pull.review == "changes_requested"_L1 ||
                             pull.mergeable == "conflicting"_L1 || hasFailed(pull.checks));
}

bool isProblem(const TagStatus &tag)
{
    return hasFailed(tag.checks);
}

// Not on the default branch, whose failure is no session's (hasFailingChecks()).
bool isProblem(const CommitStatus &commit)
{
    return !commit.isOnDefaultBranch && hasFailed(commit.checks);
}

bool hasProblem(const RepoLine &line)
{
    const auto isOne = [](const auto &one) { return isProblem(one); };
    return std::ranges::any_of(line.pulls, isOne) ||
           (line.status && (std::ranges::any_of(line.status->tags, isOne) ||
                            (line.status->commit && isProblem(*line.status->commit))));
}

// What matters most comes first: where checks run, then where the session works, then an open pull
// request, then the rest. Of each, what it changed last, then what it looked at last, which is the
// order they come in.
void sortByImportance(std::vector<RepoLine> &lines)
{
    const auto rankOf = [](const RepoLine &line) {
        const bool runs =
            std::ranges::any_of(
                line.pulls,
                [](const PullStatus &pull) { return pull.isOpen() && isRunning(pull.checks); }) ||
            (line.status && ((line.status->commit && isRunning(line.status->commit->checks)) ||
                             std::ranges::any_of(line.status->tags, [](const TagStatus &tag) {
                                 return isRunning(tag.checks);
                             })));
        const bool isOpen = std::ranges::any_of(line.pulls, &PullStatus::isOpen);
        return runs ? 0 : line.isActive ? 1 : isOpen ? 2 : 3;
    };
    std::ranges::stable_sort(lines, [&rankOf](const RepoLine &one, const RepoLine &other) {
        const int rank = rankOf(one);
        const int otherRank = rankOf(other);
        return rank != otherRank ? rank < otherRank : one.changedAt > other.changedAt;
    });
}

// The name of a repository is faded when the session does not work in it, or only looks at it while
// it changes another.
void fadeQuietOnes(std::vector<RepoLine> &lines)
{
    const bool changesOne = std::ranges::any_of(
        lines, [](const RepoLine &line) { return line.isActive && line.isChanged; });
    for (RepoLine &line : lines) {
        if (line.isStartingPoint)
            line.whyFaded = SessionParts::tr("The session works in a worktree of it");
        else if (!line.isActive)
            line.whyFaded = SessionParts::tr("Not worked in since the last prompt");
        else if (changesOne && !line.isChanged)
            line.whyFaded = SessionParts::tr("Nothing changed in it since the last prompt");
    }
}

QString shortName(const QString &repo)
{
    return repo.section(u'/', -1);
}

PullStatus linkOnly(const PullLink &link)
{
    PullStatus pull;
    pull.url = link.url;
    pull.number = link.number;
    return pull;
}

bool hasBar(const std::optional<Checks> &checks, bool showsPassed);
bool showsTag(const TagStatus &tag, SessionParts::RepoLook::Pulls pulls);
bool showsCommit(const RepoStatus &status, SessionParts::RepoLook::Pulls pulls);

// Whether its line has only its name and whether it is pushed.
bool isQuiet(const RepoLine &line, const SessionParts::RepoLook &look)
{
    if (line.hasProblem)
        return false;
    if (look.pulls == SessionParts::RepoLook::Pulls::Hidden)
        return true;
    if (!line.pulls.isEmpty())
        return false;
    return !line.status ||
           (std::ranges::none_of(line.status->tags,
                                 [&](const TagStatus &tag) { return showsTag(tag, look.pulls); }) &&
            !(showsCommit(*line.status, look.pulls) &&
              hasBar(line.status->commit->checks, look.showsPassedChecks)));
}

// A session with many subagents has a branch for each. Those of a repository with nothing to say
// share the line of the first one.
std::vector<RepoLine> foldQuietOnes(std::vector<RepoLine> lines, const SessionParts::RepoLook &look)
{
    std::vector<RepoLine> result;
    result.reserve(lines.size());
    QHash<QString, size_t> firsts; // where the first quiet one of a repository is
    QSet<QString> withOwnLine;
    for (RepoLine &line : lines) {
        const QString repo = line.repo;
        if (repo.isEmpty() || !isQuiet(line, look)) {
            withOwnLine.insert(repo);
            result.push_back(std::move(line));
            continue;
        }
        const auto first = firsts.constFind(repo);
        if (first == firsts.cend()) {
            line.hasOthersAbove = withOwnLine.contains(repo);
            firsts.insert(repo, result.size());
            result.push_back(std::move(line));
            continue;
        }
        RepoLine &shared = result[*first];
        if (shared.folded.empty()) {
            RepoLine one = shared;
            shared.folded.push_back(std::move(one));
            shared.toolTip = repo;
            shared.branch.clear();
            shared.status = nullptr;
        }
        shared.changedAt = std::max(shared.changedAt, line.changedAt);
        shared.folded.push_back(std::move(line));
    }
    return result;
}

// Without the forges, a pull request that the session linked is known by its number only.
std::vector<RepoLine> linesOf(const Session &session, const SessionParts::RepoLook &look, Time now)
{
    std::vector<RepoLine> lines;
    QSet<QString> shown;
    QSet<const RepoStatus *> placed;
    for (qsizetype i = 0; i < session.repos.size(); ++i) {
        const Repo &repo = session.repos.at(i);
        RepoLine line;
        line.isActive = isActive(session, i);
        line.changedAt = repo.changedAt;
        line.isStartingPoint = isStartingPoint(session, i);
        line.isChanged = isChangedIn(session, i);
        line.name = !repo.repo.isEmpty() ? shortName(repo.repo)
                    : repo.dir != "."_L1 ? shortName(repo.dir)
                                         : session.project.section(u'/', -1);
        line.repo = line.toolTip = repo.repo;
        if (!repo.dir.isEmpty() && repo.dir != "."_L1)
            line.toolTip += (line.toolTip.isEmpty() ? ""_L1 : "\n"_L1) + repo.dir;
        line.branch = !repo.branch.isEmpty() ? repo.branch : repo.headSha.left(7);
        for (const RepoStatus &status : session.forge) {
            if (status.dir == repo.dir && status.repo == repo.repo) {
                line.status = &status;
                line.pulls = status.pulls;
                placed.insert(&status);
                break;
            }
        }
        for (const PullStatus &pull : std::as_const(line.pulls))
            shown.insert(pull.url);
        lines.push_back(std::move(line));
    }
    for (const RepoStatus &status : session.forge) {
        if (placed.contains(&status))
            continue;
        for (const PullStatus &pull : status.pulls)
            shown.insert(pull.url);
        lines.push_back({shortName(status.repo), status.repo, {}, status.pulls, &status});
        lines.back().repo = status.repo;
    }
    for (const PullLink &link : session.pulls) {
        if (shown.contains(link.url))
            continue;
        auto line = std::ranges::find(lines, link.repo, &RepoLine::toolTip);
        if (line == lines.end())
            line = std::ranges::find(lines, shortName(link.repo), &RepoLine::name);
        if (line == lines.end()) {
            lines.push_back({shortName(link.repo), link.repo, {}, {}, nullptr});
            line = lines.end() - 1;
            line->repo = link.repo;
        }
        line->pulls.append(linkOnly(link));
    }
    fadeQuietOnes(lines);
    sortByImportance(lines);
    using Pulls = SessionParts::RepoLook::Pulls;
    for (RepoLine &line : lines) {
        line.hasProblem = hasProblem(line);
        if (look.pulls == Pulls::Problems)
            line.pulls.removeIf([](const PullStatus &pull) { return !isProblem(pull); });
        else if (look.which == SessionParts::Repos::Active)
            line.pulls.removeIf(
                [&](const PullStatus &pull) { return isOldNews(pull, session, now); });
    }
    if (look.which == SessionParts::Repos::Active) {
        std::erase_if(lines, [&look](const RepoLine &line) {
            const bool hasNews = look.pulls == Pulls::All        ? hasLivePull(line)
                                 : look.pulls == Pulls::Problems ? line.hasProblem
                                                                 : false;
            return !line.whyFaded.isEmpty() && !hasNews;
        });
    }
    return look.foldsQuiet ? foldQuietOnes(std::move(lines), look) : lines;
}

struct Chip {
    QString text; // after the number
    QColor color;
};

QColor colorOf(const PullStatus &pull)
{
    if (pull.isOpen())
        return pull.draft ? rowcolors::neutral : rowcolors::good;
    if (pull.state == "merged"_L1)
        return rowcolors::merged;
    return pull.state == "closed"_L1 ? rowcolors::bad : rowcolors::neutral;
}

// What stands beside an open one.
QList<Chip> notesOf(const PullStatus &pull, Time now)
{
    QList<Chip> notes;
    if (!pull.isOpen())
        return notes;
    if (pull.review == "approved"_L1)
        notes.append({SessionParts::tr("approved"), rowcolors::good});
    else if (pull.review == "changes_requested"_L1)
        notes.append({SessionParts::tr("changes requested"), rowcolors::attention});
    if (pull.mergeable == "conflicting"_L1)
        notes.append({SessionParts::tr("conflict"), rowcolors::bad});
    if (pull.mergeQueue > 0) {
        const auto left = pull.queueLeft(now);
        notes.append({left ? SessionParts::tr("queue %1, %2")
                                 .arg(QString::number(pull.mergeQueue),
                                      texts::timeLeft(int(left->count())))
                           : SessionParts::tr("queue %1").arg(pull.mergeQueue),
                      rowcolors::busy});
    }
    return notes;
}

bool hasUnpushed(const PullStatus &pull)
{
    return pull.isOpen() && pull.isUnpushed;
}

// "merged". Empty for one that no forge told of.
QString stateOf(const PullStatus &pull)
{
    if (pull.isOpen())
        return pull.draft ? SessionParts::tr("draft") : SessionParts::tr("open");
    if (pull.state == "merged"_L1)
        return SessionParts::tr("merged");
    return pull.state == "closed"_L1 ? SessionParts::tr("closed") : QString();
}

QString toolTipOf(const PullStatus &pull, Time now)
{
    QStringList parts{u"#%1 %2"_s.arg(pull.number).arg(pull.title).trimmed()};
    if (const QString state = stateOf(pull); !state.isEmpty())
        parts << state;
    if (pull.isOpen() && pull.review == "review_required"_L1)
        parts << SessionParts::tr("review required");
    const QList<Chip> notes = notesOf(pull, now);
    for (const Chip &note : notes)
        parts << note.text;
    if (hasUnpushed(pull))
        parts << SessionParts::tr("unpushed commits");
    if (pull.status == "no_access"_L1)
        parts << SessionParts::tr("no access");
    return parts.join(u" · "_s) + "\n"_L1 + pull.url;
}

// Only an address that is a pull request's is ever opened.
QUrl linkTo(const QString &url)
{
    return PullRequestUrl::parse(url) ? QUrl(url, QUrl::StrictMode) : QUrl();
}

QUrl tagLinkTo(const QString &url)
{
    return isTagPage(url) ? QUrl(url, QUrl::StrictMode) : QUrl();
}

QColor colorOf(const TagStatus &tag)
{
    if (!tag.checks || !tag.status.isEmpty())
        return rowcolors::neutral;
    if (tag.checks->failed > 0)
        return rowcolors::bad;
    return isRunning(tag.checks) ? rowcolors::busy : rowcolors::good;
}

bool hasTags(const RepoLine &line)
{
    return line.status && !line.status->tags.isEmpty();
}

QString toolTipOf(const TagStatus &tag)
{
    QStringList parts{SessionParts::tr("Tag %1").arg(tag.name)};
    if (tag.status == "not_pushed"_L1)
        parts << SessionParts::tr("not on the forge yet");
    else if (tag.status == "no_access"_L1)
        parts << SessionParts::tr("no access");
    else if (tag.sha.isEmpty())
        parts << SessionParts::tr("not looked up yet");
    else if (!tag.checks)
        parts << SessionParts::tr("no checks yet");
    else if (tag.checks->failed > 0)
        parts << SessionParts::tr("checks failing");
    else if (isRunning(tag.checks))
        parts << SessionParts::tr("checks running");
    else
        parts << SessionParts::tr("checks passed");
    return parts.join(u" · "_s) + "\n"_L1 + tag.url;
}

// Checks that run are polled every minute, or every 5 with little quota left. After longer than
// this, nobody knows whether they still do.
constexpr auto kChecksGoOn = std::chrono::minutes(10);
constexpr int kBarWidth = SessionParts::kLeastBar;
constexpr int kBarHeight = 5;
constexpr int kStepsUnderHeight = 3; // so that both fit in a line of text
constexpr int kBarsGap = 2;

// A symbol that stands for a label is a little larger than a dot beside one.
int dotSize(const SymbolLook &look)
{
    using Mark = SymbolLook::Mark;
    return look.state == Mark::Symbol || look.status == Mark::Symbol ? 10 : RowLine::kDot;
}

bool showsChecks(const std::optional<Checks> &checks, bool showsPassed)
{
    return checks && (showsPassed || isRunning(checks) || hasFailed(checks));
}

// Those that only wait in a queue do not move a bar.
bool areRunning(const QList<Session::GoingChecks> &going, Time now)
{
    return std::ranges::any_of(going, [now](const Session::GoingChecks &one) {
        return one.checks->running > 0 && now - one.polledAt < kChecksGoOn;
    });
}

// Skipped checks have no part in it.
bool hasBar(const std::optional<Checks> &checks, bool showsPassed)
{
    return showsChecks(checks, showsPassed) &&
           checks->passed + checks->failed + checks->running + checks->queued > 0;
}

// The bar, and the time left. Skipped checks get no segment, and a bar of nothing but them none.
// Those that passed are green only once none runs or waits, so that green says that CI is done.
// The percentage is of those that are done, so it is 100 only when all are.
void addChecks(RowLine &line, const std::optional<Checks> &checks, bool showsPassed, Time polledAt,
               Time now, bool hasPercent = false)
{
    if (!showsChecks(checks, showsPassed))
        return;
    std::vector<std::pair<QColor, int>> segments;
    for (const auto &[color, count] :
         {std::pair{isRunning(checks) ? rowcolors::busy : rowcolors::good, checks->passed},
          std::pair{rowcolors::bad, checks->failed},
          std::pair{rowcolors::attention, checks->running},
          std::pair{rowcolors::neutral, checks->queued}}) {
        if (count > 0)
            segments.emplace_back(color, count);
    }
    if (segments.empty())
        return;
    const QString toolTip = SessionParts::checksToolTip(*checks, polledAt, now);
    RowPart *bar = line.shape(RowPart::Kind::Segments, kBarWidth, kBarHeight);
    if (!bar)
        return; // the time left says nothing without it
    bar->segments = std::move(segments);
    bar->toolTip = toolTip;
    // Those that only wait in a queue do not move it.
    bar->isBusy = checks->running > 0 && now - polledAt < kChecksGoOn;
    // Whole or not at all.
    const auto add = [&](const QString &what, Look look, const QColor &color = {}) {
        if (line.room() < line.textWidth(what, look))
            return;
        if (RowPart *text = line.text(what, look)) {
            text->toolTip = toolTip;
            text->color = color;
        }
    };
    if (hasPercent) {
        const qint64 done = qint64(checks->passed) + checks->failed;
        const qint64 all = done + checks->running + checks->queued;
        add(SessionParts::percent(int(done * 100 / all), false), Look::SmallStrong);
    }
    if (const auto left = checks->left(polledAt, now))
        add(texts::timeLeft(int(left->count())), Look::SmallDim,
            *left <= std::chrono::seconds(0) ? rowcolors::late : QColor());
}

// The checks of several as if they were of one. It is as old as the oldest, and takes as long as
// the one that takes longest, of those that tell.
struct CombinedChecks {
    std::optional<Checks> checks;
    Time polledAt{};

    void add(const std::optional<Checks> &more, Time morePolledAt, Time now)
    {
        if (!more)
            return;
        const auto left = more->left(morePolledAt, now);
        const auto leftBefore = checks ? checks->left(polledAt, now) : std::nullopt;
        polledAt = checks ? std::min(polledAt, morePolledAt) : morePolledAt;
        if (!checks)
            checks.emplace();
        checks->total += more->total;
        checks->passed += more->passed;
        checks->failed += more->failed;
        checks->running += more->running;
        checks->queued += more->queued;
        checks->skipped += more->skipped;
        checks->failing += more->failing;
        checks->etaSeconds.reset();
        const auto longest = std::max(left, leftBefore);
        const auto since = isSet(polledAt)
                               ? std::chrono::duration_cast<std::chrono::seconds>(now - polledAt)
                               : std::chrono::seconds(0);
        checks->isOverdue = longest && *longest <= std::chrono::seconds(0);
        checks->overdueSeconds = 0;
        if (longest && !checks->isOverdue)
            checks->etaSeconds = int((*longest + since).count());
        else if (longest && *longest < std::chrono::seconds(0))
            checks->overdueSeconds = std::max(1, int((-*longest - since).count()));
    }
};

// Pull requests that share a chip, or a single one.
using PullGroup = QList<const PullStatus *>;

// What the forges say of a line. A commit has only the bar of its checks.
using LineItem = std::variant<PullGroup, const TagStatus *, const CommitStatus *>;

bool isRunning(const PullStatus &pull)
{
    return pull.isOpen() && isRunning(pull.checks);
}

bool isRunning(const LineItem &item)
{
    if (const auto *pulls = std::get_if<PullGroup>(&item))
        return isRunning(*pulls->constFirst());
    if (const auto *const *tag = std::get_if<const TagStatus *>(&item))
        return isRunning((*tag)->checks);
    return isRunning(std::get<const CommitStatus *>(item)->checks);
}

// From so many on they share a chip: two are as short as "2 merged", and can be opened.
constexpr qsizetype kLeastInGroup = 3;

// Whether they say the same but for their numbers, which are news no more: "9 merged". One that has
// a problem, whose checks run, or with a word beside its number says something of its own.
bool isPlain(const PullStatus &pull)
{
    return !isProblem(pull) && !isRunning(pull) && notesOf(pull, {}).isEmpty();
}

bool saysTheSame(const PullStatus &one, const PullStatus &other)
{
    return one.state == other.state && one.draft == other.draft &&
           (!one.isOpen() || one.checks.has_value() == other.checks.has_value());
}

// Each group has the place of its first one.
std::vector<PullGroup> groupsOf(const QList<PullStatus> &pulls, bool groupsSame)
{
    std::vector<PullGroup> groups;
    for (const PullStatus &pull : pulls) {
        const auto known = std::ranges::find_if(groups, [&](const PullGroup &group) {
            return groupsSame && isPlain(pull) && isPlain(*group.constFirst()) &&
                   saysTheSame(*group.constFirst(), pull);
        });
        if (known == groups.end())
            groups.push_back({&pull});
        else
            known->append(&pull);
    }
    std::vector<PullGroup> result;
    for (const PullStatus &pull : pulls) {
        const auto group = std::ranges::find_if(
            groups, [&pull](const PullGroup &one) { return one.contains(&pull); });
        if (group->size() < kLeastInGroup)
            result.push_back({&pull});
        else if (group->constFirst() == &pull)
            result.push_back(*group);
    }
    return result;
}

// "9 merged"
QString groupText(const PullGroup &group)
{
    const PullStatus &pull = *group.constFirst();
    const QString text =
        pull.isOpen() ? pull.draft ? SessionParts::tr("%1 drafts") : SessionParts::tr("%1 open")
        : pull.state == "merged"_L1 ? SessionParts::tr("%1 merged")
        : pull.state == "closed"_L1 ? SessionParts::tr("%1 closed")
                                    : SessionParts::tr("%1 PRs");
    return text.arg(QString::number(group.size()));
}

QString toolTipOf(const PullGroup &group, Time now)
{
    QStringList lines;
    for (const PullStatus *pull : group)
        lines << toolTipOf(*pull, now);
    return lines.join(u'\n');
}

// In the order they show: those whose checks run, unless the look hides checks, then the pull
// requests, the tags and the commits. With `problemsFirst`, the pull requests with a problem are
// before all of them.
std::vector<LineItem> itemsOf(const QList<PullStatus> &pulls, const QList<const TagStatus *> &tags,
                              const QList<const CommitStatus *> &commits,
                              const SessionParts::RepoLook &look)
{
    std::vector<LineItem> items;
    items.reserve(size_t(pulls.size() + tags.size() + commits.size()));
    for (const PullGroup &group : groupsOf(pulls, look.groupsPulls))
        items.emplace_back(group);
    items.insert(items.end(), tags.begin(), tags.end());
    items.insert(items.end(), commits.begin(), commits.end());
    std::ranges::stable_partition(items, [](const LineItem &item) { return isRunning(item); });
    if (look.problemsFirst) {
        std::ranges::stable_partition(items, [](const LineItem &item) {
            const auto *group = std::get_if<PullGroup>(&item);
            return group && isProblem(*group->constFirst());
        });
    }
    return items;
}

// What stands after the number of an open one: its review, and its checks.
void addPullState(RowLine &line, const PullStatus &pull, const SessionParts::RepoLook &look,
                  Time now)
{
    const QList<Chip> notes = notesOf(pull, now);
    for (const Chip &note : notes) {
        if (RowPart *text = line.text(note.text, Look::Small))
            text->color = note.color;
    }
    if (pull.isOpen())
        addChecks(line, pull.checks, look.showsPassedChecks, pull.polledAt, now);
}

void addPullChip(RowLine &line, const PullStatus &pull, const SessionParts::RepoLook &look,
                 Time now)
{
    if (RowPart *chip = line.badge("#"_L1 + QString::number(pull.number), colorOf(pull))) {
        chip->toolTip = toolTipOf(pull, now);
        chip->link = linkTo(pull.url);
    }
    addPullState(line, pull, look, now);
}

// The checks of open ones all passed, as none run and none has a problem.
void addGroupChip(RowLine &line, const PullGroup &group, const SessionParts::RepoLook &look,
                  Time now)
{
    if (group.size() == 1) {
        addPullChip(line, *group.constFirst(), look, now);
        return;
    }
    if (RowPart *chip = line.badge(groupText(group), colorOf(*group.constFirst())))
        chip->toolTip = toolTipOf(group, now);
    if (!group.constFirst()->isOpen())
        return;
    CombinedChecks all;
    for (const PullStatus *pull : group)
        all.add(pull->checks, pull->polledAt, now);
    addChecks(line, all.checks, look.showsPassedChecks, all.polledAt, now);
}

void addTagChip(RowLine &line, const TagStatus &tag, bool showsPassed, Time now)
{
    if (RowPart *chip = line.badge(tag.name, colorOf(tag))) {
        chip->toolTip = toolTipOf(tag);
        chip->link = tagLinkTo(tag.url);
    }
    addChecks(line, tag.checks, showsPassed, tag.polledAt, now);
}

// As far as they fit: the first `most` pull requests, and how many more there are.
void addItems(RowLine &line, const std::vector<LineItem> &items, qsizetype most,
              const SessionParts::RepoLook &look, Time now)
{
    PullGroup pulls; // that are still to come
    for (const LineItem &item : items) {
        if (const auto *group = std::get_if<PullGroup>(&item))
            pulls << *group;
    }
    // When not all fit, the last thing after them says how many do not.
    const int moreWidth = line.badgeWidth(u"+99"_s) + RowLine::kGap;
    for (const LineItem &item : items) {
        if (const auto *const *tag = std::get_if<const TagStatus *>(&item)) {
            const int forRest = pulls.isEmpty() ? 0 : moreWidth;
            if (line.room() < line.badgeWidth((*tag)->name) + forRest)
                continue;
            line.reserve(forRest);
            addTagChip(line, **tag, look.showsPassedChecks, now);
            line.reserve(-forRest);
        } else if (const auto *const *commit = std::get_if<const CommitStatus *>(&item)) {
            const int forRest = pulls.isEmpty() ? 0 : moreWidth;
            line.reserve(forRest);
            addChecks(line, (*commit)->checks, look.showsPassedChecks, (*commit)->polledAt, now);
            line.reserve(-forRest);
        } else if (!pulls.isEmpty()) {
            const auto &group = std::get<PullGroup>(item);
            const int forRest = pulls.size() > group.size() ? moreWidth : 0;
            const QString text = group.size() > 1
                                     ? groupText(group)
                                     : "#"_L1 + QString::number(group.constFirst()->number);
            if (most <= 0 || line.room() < line.badgeWidth(text) + forRest) {
                if (RowPart *more = line.text(u"+%1"_s.arg(pulls.size()), Look::SmallDim)) {
                    more->toolTip = toolTipOf(pulls, now);
                    if (look.pulls == SessionParts::RepoLook::Pulls::Problems)
                        more->color = rowcolors::bad;
                }
                pulls.clear(); // all are counted
                continue;
            }
            line.reserve(forRest);
            addGroupChip(line, group, look, now);
            line.reserve(-forRest);
            pulls.remove(0, group.size());
            --most;
        }
    }
}

// Whether a tag of the session names that commit, so that both have the same checks.
bool isTagged(const RepoStatus &status)
{
    return status.commit && std::ranges::any_of(status.tags, [&](const TagStatus &tag) {
               return tag.sha == status.commit->sha;
           });
}

// Why the forge says nothing of it, or empty.
QString stateOf(const RepoLine &repo)
{
    if (!repo.status)
        return {};
    const QString &status = repo.status->status;
    if (status == "not_pushed"_L1)
        return SessionParts::tr("not pushed");
    if (status == "no_access"_L1)
        return SessionParts::tr("no access");
    if (status == "token_failing"_L1)
        return SessionParts::tr("token rejected");
    return {};
}

// Of branches that share a line, "not pushed" when all are, else "3 not pushed".
void addRepoState(RowLine &line, const RepoLine &repo)
{
    if (repo.folded.empty()) {
        line.text(stateOf(repo), Look::SmallFaint);
        return;
    }
    std::vector<std::pair<QString, size_t>> counts;
    for (const RepoLine &one : repo.folded) {
        const QString state = stateOf(one);
        if (state.isEmpty())
            continue;
        const auto known = std::ranges::find(counts, state, &std::pair<QString, size_t>::first);
        if (known == counts.end())
            counts.emplace_back(state, 1);
        else
            ++known->second;
    }
    for (const auto &[state, count] : counts)
        line.text(count == repo.folded.size() ? state : QString::number(count) + u' ' + state,
                  Look::SmallFaint);
}

bool showsTag(const TagStatus &tag, SessionParts::RepoLook::Pulls pulls)
{
    return pulls == SessionParts::RepoLook::Pulls::All || isProblem(tag);
}

// Those of a commit with no tag that shows them.
bool showsCommit(const RepoStatus &status, SessionParts::RepoLook::Pulls pulls)
{
    return status.commit && !isTagged(status) &&
           (pulls == SessionParts::RepoLook::Pulls::All || isProblem(*status.commit));
}

// What the forges say of a repository, after its name.
void addForge(RowLine &line, const RepoLine &repo, const SessionParts::RepoLook &look, Time now)
{
    QList<const TagStatus *> tags; // of releases, with the checks that they set off
    QList<const CommitStatus *> commits;
    if (repo.status) {
        for (const TagStatus &tag : repo.status->tags) {
            if (showsTag(tag, look.pulls))
                tags << &tag;
        }
        if (showsCommit(*repo.status, look.pulls))
            commits << &*repo.status->commit;
    }
    addItems(line, itemsOf(repo.pulls, tags, commits, look), repo.pulls.size(), look, now);
    addRepoState(line, repo);
}

// Checks that are worth a place with no pull request to belong to: those that all passed are not.
bool isNews(const std::optional<Checks> &checks)
{
    return checks && (isRunning(checks) || checks->failed > 0);
}

// What stands beside a title in place of the lines.
struct PullsBeside {
    QList<PullStatus> pulls; // those that are over last
    qsizetype most = 0;      // that have a chip
    QList<const TagStatus *> tags;
    QList<const CommitStatus *> commits;
};

PullsBeside pullsBeside(const Session &session, const SessionParts::RepoLook &look, Time now)
{
    PullsBeside beside;
    if (session.forge.isEmpty() && session.pulls.isEmpty())
        return beside;
    QList<PullStatus> over;
    for (const RepoLine &repo : linesOf(session, look, now)) {
        for (const PullStatus &pull : repo.pulls)
            (isOver(pull) ? over : beside.pulls).append(pull);
        if (!repo.status)
            continue;
        for (const TagStatus &tag : repo.status->tags) {
            if (isNews(tag.checks) && showsTag(tag, look.pulls))
                beside.tags.append(&tag);
        }
        if (showsCommit(*repo.status, look.pulls) && isNews(repo.status->commit->checks) &&
            showsChecks(repo.status->commit->checks, look.showsPassedChecks))
            beside.commits.append(&*repo.status->commit);
    }
    beside.most = std::max(beside.pulls.size(), qsizetype(1));
    beside.pulls += over;
    return beside;
}

// Of the summary: those of one state together, in this order.
int placeOf(const PullStatus &pull)
{
    if (pull.isOpen())
        return pull.draft ? 1 : 0;
    return !isOver(pull) ? 2 : pull.state == "merged"_L1 ? 3 : 4;
}

// A number that can be opened says as much as "1 open". Whole or not at all.
void addCount(RowLine &line, const PullGroup &group, Time now)
{
    const PullStatus &first = *group.constFirst();
    const bool isOne = group.size() == 1;
    const QString text = isOne ? "#"_L1 + QString::number(first.number) : groupText(group);
    if (line.room() < line.badgeWidth(text))
        return;
    if (RowPart *chip = line.badge(text, colorOf(first))) {
        chip->toolTip = toolTipOf(group, now);
        if (isOne)
            chip->link = linkTo(first.url);
    }
}

// What the open ones wait for, and how many of them do: "2 in conflict". Problems come first, and
// after one that has no room there is nothing more, or "1 approved" would hide it.
void addOpenNotes(RowLine &line, const PullGroup &open, Time now)
{
    bool isFull = false;
    const auto add = [&](const PullGroup &which, const QString &text, const QColor &color) {
        if (which.isEmpty())
            return;
        isFull = isFull || line.room() < line.textWidth(text, Look::Small);
        if (isFull)
            return;
        if (RowPart *part = line.text(text, Look::Small)) {
            part->color = color;
            part->toolTip = toolTipOf(which, now);
        }
    };
    if (open.size() == 1) {
        const QList<Chip> notes = notesOf(*open.constFirst(), now);
        for (const Chip &note : notes)
            add(open, note.text, note.color);
        return;
    }
    const auto addCounted = [&](const QString &text, const QColor &color, auto isOne) {
        PullGroup which;
        std::ranges::copy_if(open, std::back_inserter(which), isOne);
        add(which, text.arg(which.size()), color);
    };
    addCounted(SessionParts::tr("%1 in conflict"), rowcolors::bad,
               [](const PullStatus *pull) { return pull->mergeable == "conflicting"_L1; });
    addCounted(SessionParts::tr("%1 failing"), rowcolors::bad,
               [](const PullStatus *pull) { return hasFailed(pull->checks); });
    addCounted(SessionParts::tr("%1 with changes requested"), rowcolors::attention,
               [](const PullStatus *pull) { return pull->review == "changes_requested"_L1; });
    addCounted(SessionParts::tr("%1 approved"), rowcolors::good,
               [](const PullStatus *pull) { return pull->review == "approved"_L1; });
    addCounted(SessionParts::tr("%1 in the queue"), rowcolors::busy,
               [](const PullStatus *pull) { return pull->mergeQueue > 0; });
}

QString titleOf(const RepoLine &repo)
{
    if (!repo.folded.empty()) {
        const QString count = QString::number(repo.folded.size());
        return repo.name + u" · "_s +
               (repo.hasOthersAbove ? SessionParts::tr("%1 more branches").arg(count)
                                    : SessionParts::tr("%1 branches").arg(count));
    }
    return repo.branch.isEmpty() ? repo.name : repo.name + u" · "_s + repo.branch;
}

// "shop · fix-login: #7 changes requested, conflict; v1.2 checks failing"
QString describe(const RepoLine &repo)
{
    if (!repo.hasProblem)
        return titleOf(repo);
    const QString failing = SessionParts::tr("checks failing");
    QStringList problems;
    for (const PullStatus &pull : repo.pulls) {
        if (!isProblem(pull))
            continue;
        QStringList what;
        if (pull.review == "changes_requested"_L1)
            what << SessionParts::tr("changes requested");
        if (pull.mergeable == "conflicting"_L1)
            what << SessionParts::tr("conflict");
        if (hasFailed(pull.checks))
            what << failing;
        problems << u"#%1 %2"_s.arg(QString::number(pull.number), what.join(u", "_s));
    }
    if (repo.status) {
        for (const TagStatus &tag : repo.status->tags) {
            if (isProblem(tag))
                problems << tag.name + u' ' + failing;
        }
        if (repo.status->commit && isProblem(*repo.status->commit) && !isTagged(*repo.status))
            problems << failing;
    }
    return titleOf(repo) + u": "_s + problems.join(u"; "_s);
}

// The branches that share its line: "fix-login: not pushed".
QStringList foldedNames(const RepoLine &repo)
{
    QStringList names;
    for (const RepoLine &one : repo.folded) {
        const QString state = stateOf(one);
        const QString name = one.branch.isEmpty() ? one.toolTip.section(u'\n', -1) : one.branch;
        names << (state.isEmpty() ? name : name + u": "_s + state);
    }
    return names;
}

QString aboutRepo(const RepoLine &repo, Time now)
{
    QStringList about{repo.toolTip, repo.branch, repo.whyFaded};
    about += foldedNames(repo);
    if (isSet(repo.changedAt))
        about << SessionParts::tr("Last changed: %1").arg(texts::moment(repo.changedAt, now));
    about.removeAll(QString());
    return about.join(u'\n');
}

// How many pull requests that are not open the details show of a repository before the button.
constexpr qsizetype kMostNotOpen = 5;

// Takes the others away, and tells how many. The newest ones are first.
qsizetype leaveOutOlder(RepoLine &repo)
{
    qsizetype shown = 0;
    return repo.pulls.removeIf(
        [&shown](const PullStatus &pull) { return !pull.isOpen() && ++shown > kMostNotOpen; });
}

// A pull request or a tag in a line of its own: its chip, its title as far as there is room, how it
// goes, and its state at the right.
void addItemInFull(RowLine &line, const LineItem &item, int chipWidth, int stateWidth, Time now)
{
    if (const auto *const *tag = std::get_if<const TagStatus *>(&item)) {
        addTagChip(line, **tag, true, now);
        return;
    }
    const PullStatus &pull = *std::get<PullGroup>(item).constFirst();
    const QString number = "#"_L1 + QString::number(pull.number);
    const QUrl link = linkTo(pull.url);
    const QString toolTip = toolTipOf(pull, now);
    if (RowPart *chip = line.badge(number, colorOf(pull))) {
        chip->toolTip = toolTip;
        chip->link = link;
    }
    line.skip(chipWidth - line.badgeWidth(number));
    if (stateWidth > 0)
        line.column(stateOf(pull), Look::SmallDim, stateWidth);
    // A list does not say it, since work that goes on has such commits most of the time.
    const auto addRest = [&](RowLine &to) {
        if (hasUnpushed(pull)) {
            if (RowPart *text = to.text(SessionParts::tr("unpushed commits"), Look::SmallDim))
                text->toolTip = SessionParts::tr("The session has commits that are not pushed yet. "
                                                 "The checks are of the last one that is.");
        }
        addPullState(to, pull, SessionParts::RepoLook(), now);
    };
    constexpr int kPlenty = 10000;
    RowDrawing measured;
    RowLine rest = line.elsewhere(measured, kPlenty);
    addRest(rest);
    // The rest gives way only where hardly a word of the title would be left: the tooltip has it.
    const int room = std::max(line.room() - (kPlenty - rest.room()), std::min(70, line.room() / 3));
    if (RowPart *title = line.text(pull.title, Look::Small, room)) {
        title->toolTip = toolTip;
        title->link = link;
    }
    addRest(line);
}

// "+5 more", in the longest form that leaves room for the line itself.
struct MoreRepos {
    QString text;
    QString toolTip;
    bool hasProblem = false;
};

MoreRepos moreOf(const std::vector<RepoLine> &lines, const std::vector<int> &rest,
                 const RowLine &line)
{
    MoreRepos more;
    if (rest.empty())
        return more;
    QStringList names;
    int problems = 0;
    for (const int index : rest) {
        const RepoLine &repo = lines.at(size_t(index));
        problems += repo.hasProblem ? 1 : 0;
        if (repo.folded.empty())
            names << describe(repo);
        for (const RepoLine &one : repo.folded)
            names << describe(one);
    }
    more.toolTip = names.join(u'\n');
    more.hasProblem = problems > 0;
    const QString count = QString::number(names.size());
    QStringList forms{SessionParts::tr("+%1 more").arg(count), u'+' + count};
    if (more.hasProblem)
        forms.prepend(
            SessionParts::tr("+%1 more, %2 with a problem").arg(count, QString::number(problems)));
    for (const QString &form : std::as_const(forms)) {
        more.text = form;
        if (line.textWidth(form, Look::SmallDim) <= line.room() / 3)
            break;
    }
    return more;
}

} // namespace

SessionParts::RepoLook::RepoLook(const SessionLook &look)
    : which(Repos::Active),
      pulls(look.pulls == SessionLook::Pulls::Hidden || look.pulls == SessionLook::Pulls::Summary
                ? Pulls::Hidden
            : look.pulls == SessionLook::Pulls::Problems ? Pulls::Problems
                                                         : Pulls::All),
      showsPassedChecks(look.pulls == SessionLook::Pulls::All),
      problemsFirst(look.mostBranches().has_value()),
      foldsQuiet(true),
      groupsPulls(true)
{
}

int SessionParts::repoLines(const Session &session, const RepoLook &look, Time now)
{
    // As many as linesOf() makes: it is counted for every row, and most have no pull request.
    if (session.forge.isEmpty() && session.pulls.isEmpty()) {
        if (look.which == Repos::All)
            return int(session.repos.size());
        QSet<QString> active; // the repositories, when their branches share a line
        QSet<QString> changed;
        for (qsizetype i = 0; i < session.repos.size(); ++i) {
            if (!isActive(session, i))
                continue;
            const QString &repo = session.repos.at(i).repo;
            const QString line =
                look.foldsQuiet && !repo.isEmpty() ? repo : u'\n' + QString::number(i);
            active.insert(line);
            if (isChangedIn(session, i))
                changed.insert(line);
        }
        return int(changed.isEmpty() ? active.size() : changed.size());
    }
    return int(linesOf(session, look, now).size());
}

SessionParts::RepoPick SessionParts::pickRepos(const Session &session, const RepoLook &look,
                                               int most, Time now)
{
    std::vector<int> all;
    if (session.forge.isEmpty() && session.pulls.isEmpty()) {
        all.resize(size_t(repoLines(session, look, now)));
        std::iota(all.begin(), all.end(), 0);
    } else {
        const std::vector<RepoLine> lines = linesOf(session, look, now);
        all.resize(lines.size());
        std::iota(all.begin(), all.end(), 0);
        std::ranges::stable_partition(
            all, [&lines](int index) { return lines[size_t(index)].hasProblem; });
    }
    const auto end = all.begin() + std::min(std::ptrdiff_t(all.size()), std::ptrdiff_t(most));
    return {{all.begin(), end}, {end, all.end()}};
}

void SessionParts::addRepoLine(RowLine &line, const Session &session, const RepoLook &look,
                               int index, Time now, const std::vector<int> &rest)
{
    const std::vector<RepoLine> lines = linesOf(session, look, now);
    const RepoLine &repo = lines.at(size_t(index));
    const MoreRepos more = moreOf(lines, rest, line);
    const int forMore =
        more.text.isEmpty() ? 0 : line.textWidth(more.text, Look::SmallDim) + RowLine::kGap;
    line.reserve(forMore);

    const bool showsPulls = look.pulls != SessionParts::RepoLook::Pulls::Hidden;
    const bool isAlone = !showsPulls || (repo.pulls.isEmpty() && !hasTags(repo));
    const int nameRoom = std::max(80, line.room() * 2 / 5);
    const Look nameLook = repo.whyFaded.isEmpty() ? Look::SmallDim : Look::SmallFaint;
    if (RowPart *name = line.text(titleOf(repo), nameLook, isAlone ? -1 : nameRoom))
        name->toolTip = aboutRepo(repo, now);

    if (showsPulls)
        addForge(line, repo, look, now);
    else
        addRepoState(line, repo);

    line.reserve(-forMore);
    if (RowPart *text = line.text(more.text, Look::SmallDim)) {
        text->toolTip = more.toolTip;
        if (more.hasProblem)
            text->color = rowcolors::bad;
    }
}

void SessionParts::addReposInFull(RowDrawing &drawing, const RowStyle &style, int width,
                                  const Session &session, bool showsOlder, Time now)
{
    constexpr int kBetween = 8; // two repositories
    const int height = style.lineHeight() + 4;
    const RepoLook look;
    bool isFirst = true;
    for (RepoLine &repo : linesOf(session, look, now)) {
        if (!showsOlder)
            leaveOutOlder(repo);
        if (!std::exchange(isFirst, false))
            drawing.height += kBetween;
        RowLine heading(drawing, style, 0, width, drawing.height, height);
        drawing.height += height;
        heading.icon(icons::Icon::Project, Look::SmallDim);
        const int inset = width - heading.room();
        const QString state = stateOf(repo);
        const int forState =
            state.isEmpty() ? 0 : heading.textWidth(state, Look::SmallFaint) + RowLine::kGap;
        const bool hasChecks = repo.status && showsCommit(*repo.status, look.pulls) &&
                               hasBar(repo.status->commit->checks, true);
        const int forChecks = hasChecks ? kBarWidth + RowLine::kGap : 0;
        const Look nameLook = repo.whyFaded.isEmpty() ? Look::Small : Look::SmallFaint;
        if (RowPart *name = heading.text(titleOf(repo), nameLook,
                                         std::max(80, heading.room() - forState - forChecks)))
            name->toolTip = aboutRepo(repo, now);
        if (hasChecks)
            addChecks(heading, repo.status->commit->checks, true, repo.status->commit->polledAt,
                      now);
        addRepoState(heading, repo);

        QList<const TagStatus *> tags;
        if (repo.status) {
            for (const TagStatus &tag : repo.status->tags)
                tags << &tag;
        }
        const std::vector<LineItem> items = itemsOf(repo.pulls, tags, {}, look);
        int chipWidth = 0;
        int stateWidth = 0;
        for (const PullStatus &pull : std::as_const(repo.pulls)) {
            chipWidth =
                std::max(chipWidth, heading.badgeWidth("#"_L1 + QString::number(pull.number)));
            stateWidth = std::max(stateWidth, heading.textWidth(stateOf(pull), Look::SmallDim));
        }
        for (const LineItem &item : items) {
            RowLine line(drawing, style, inset, width, drawing.height, height);
            drawing.height += height;
            addItemInFull(line, item, chipWidth, stateWidth, now);
        }
    }
}

void SessionParts::stopChecks(RowDrawing &drawing)
{
    for (RowPart &part : drawing.parts) {
        using Kind = RowPart::Kind;
        if (part.kind == Kind::Segments || part.kind == Kind::Steps || part.kind == Kind::Meter)
            part.isBusy = false;
    }
}

int SessionParts::olderPulls(const Session &session, Time now)
{
    if (session.forge.isEmpty() && session.pulls.isEmpty())
        return 0;
    qsizetype older = 0;
    for (RepoLine &repo : linesOf(session, {}, now))
        older += leaveOutOlder(repo);
    return int(older);
}

void SessionParts::addPulls(RowLine &line, const Session &session, const RepoLook &look, Time now)
{
    const PullsBeside beside = pullsBeside(session, look, now);
    addItems(line, itemsOf(beside.pulls, beside.tags, beside.commits, look), beside.most, look,
             now);
}

bool SessionParts::hasPulls(const Session &session, const RepoLook &look, Time now)
{
    const PullsBeside beside = pullsBeside(session, look, now);
    return !beside.pulls.isEmpty() || !beside.tags.isEmpty() || !beside.commits.isEmpty();
}

int SessionParts::pullsWidth(const Session &session, const RepoLook &look, Time now,
                             const RowStyle &style)
{
    if (session.forge.isEmpty() && session.pulls.isEmpty())
        return 0;
    constexpr int kPlenty = 10000;
    RowDrawing measured;
    RowLine line(measured, style, 0, kPlenty, 0, style.lineHeight());
    addPulls(line, session, look, now);
    return kPlenty - line.room();
}

void SessionParts::addPullsSummary(RowLine &line, const Session &session, Time now)
{
    PullsBeside all = pullsBeside(session, Repos::Active, now);
    std::ranges::stable_sort(all.pulls, {}, placeOf);
    std::vector<PullGroup> groups; // of one state each
    PullGroup open;
    CombinedChecks checks;
    for (const PullStatus &pull : std::as_const(all.pulls)) {
        if (groups.empty() || placeOf(*groups.back().constFirst()) != placeOf(pull))
            groups.emplace_back();
        groups.back() << &pull;
        if (!pull.isOpen())
            continue;
        open << &pull;
        checks.add(pull.checks, pull.polledAt, now);
    }
    for (const TagStatus *tag : std::as_const(all.tags))
        checks.add(tag->checks, tag->polledAt, now);
    for (const CommitStatus *commit : std::as_const(all.commits))
        checks.add(commit->checks, commit->polledAt, now);

    // First, so that the bars of all rows are at one place, under those of the progress.
    addChecks(line, checks.checks, true, checks.polledAt, now, true);
    const auto isLive = [](const PullGroup &group) { return !isOver(*group.constFirst()); };
    for (const PullGroup &group : groups) {
        if (isLive(group))
            addCount(line, group, now);
    }
    addOpenNotes(line, open, now);
    for (const TagStatus *tag : std::as_const(all.tags)) {
        if (line.room() < line.badgeWidth(tag->name))
            continue;
        if (RowPart *chip = line.badge(tag->name, colorOf(*tag))) {
            chip->toolTip = toolTipOf(*tag);
            chip->link = tagLinkTo(tag->url);
        }
    }
    for (const PullGroup &group : groups) {
        if (!isLive(group))
            addCount(line, group, now);
    }
}

bool SessionParts::hasPullsSummary(const Session &session, Time now)
{
    return hasPulls(session, Repos::Active, now);
}

std::vector<SessionParts::Tag> SessionParts::tagsOf(const Session &session)
{
    std::vector<Tag> tags;
    if (session.stuck)
        tags.push_back({tr("possibly stuck"),
                        session.isLeftOut() ? rowcolors::neutral : rowcolors::attention,
                        tr("Nothing has come from it for a while."), false});
    // While the session goes on it may see to it, and the chip of the pull request says it.
    const bool isUnderWay = session.work && !session.work->isLeft &&
                            session.work->reason == WorkStatus::Reason::ChecksFailed;
    if (hasFailingChecks(session.forge) && !isUnderWay)
        tags.push_back({tr("checks failing"), rowcolors::bad, failingToolTip(session), false});
    if (session.stale)
        tags.push_back({tr("stale"), rowcolors::neutral,
                        tr("Nothing has come from it for so long that it may be gone."), false});
    if (session.archived)
        tags.push_back({tr("hidden"), rowcolors::neutral,
                        tr("Left out of the lists, by hand or as it was idle or over for long. "
                           "Something new in the session brings it back."),
                        false});
    return tags;
}

namespace
{

// A tag or a branch as a badge has it: "v1.2.0" of "cli/v1.2.0", and never long.
QString shortRef(const QString &name)
{
    constexpr qsizetype kMost = 20;
    const QString last = name.section(u'/', -1);
    return last.size() <= kMost ? last : last.first(kMost - 1) + u'…';
}

} // namespace

std::optional<SessionParts::Tag> SessionParts::workTag(const Session &session)
{
    const auto work = workBadge(session);
    if (!work)
        return std::nullopt;
    if (*work == WorkStatus::Kind::ReadyToMerge)
        return Tag{tr("ready to merge"), rowcolors::good, troubleText(*session.work), false};
    if (*work == WorkStatus::Kind::TagPassed)
        return Tag{tr("%1 passed").arg(shortRef(session.work->tag)), rowcolors::good,
                   tr("Every check of the tag %1 passed.").arg(session.work->tag), false};
    if (*work == WorkStatus::Kind::Pushed)
        return Tag{tr("pushed to %1").arg(shortRef(session.work->branch)), rowcolors::merged,
                   tr("Its work was pushed to %1, the default branch, and no pull request of it is "
                      "open.")
                       .arg(session.work->branch),
                   false};
    return Tag{tr("merged"), rowcolors::merged,
               tr("Its work is merged, and no pull request of it is open."), false};
}

SessionParts::Tag SessionParts::categoryTag(const SessionCategory &category)
{
    const bool isManual = category.source == SessionCategory::Source::Manual;
    const QColor color(category.color);
    return {category.name, color.isValid() ? color : rowcolors::neutral,
            isManual ? tr("Category: %1").arg(category.name)
                     : tr("Category: %1, the default of its project").arg(category.name),
            !isManual};
}

void SessionParts::addTag(RowLine &line, const Tag &tag)
{
    if (RowPart *badge = line.badge(tag.text, tag.color)) {
        badge->toolTip = tag.toolTip;
        badge->isItalic = tag.isItalic;
    }
}

void SessionParts::addNotice(RowLine &line, const Notice &notice)
{
    RowPart *bell = line.icon(icons::Icon::Notifications, Look::Small);
    if (!bell)
        return;
    bell->color = rowcolors::notified;
    bell->toolTip = tr("Sent a notification: %1").arg(texts::fullMoment(notice.time));
    QStringList what{noticeHeading(notice.kind, notice.reason), noticeAbout(notice)};
    what.removeAll(QString());
    if (!what.isEmpty())
        bell->toolTip += u'\n' + what.join(u": "_s);
}

int SessionParts::attentionWidth(const RowLine &line, const Session &session)
{
    const int icons =
        (session.isRenamed ? 1 : 0) + (session.attention ? 1 : 0) + int(session.switches.size());
    return icons * (line.iconSize() + RowLine::kGap);
}

QString SessionParts::attentionToolTip(const Session &session, const AttentionChoices &choices,
                                       Time now)
{
    if (!session.attention)
        return {};
    const QString said = texts::attention(choices, *session.attention, now);
    const AttentionChoice *level = choices.levelOf(session.attention);
    return level && !level->about.isEmpty() ? said + u'\n' + level->about : said;
}

void SessionParts::addAttention(RowLine &line, const Session &session,
                                const AttentionChoices &choices, Time now, Attention look)
{
    const auto add = [&](const AttentionChoice *choice, const QString &text, int room) {
        const QString toolTip =
            choice && !choice->about.isEmpty() ? text + u'\n' + choice->about : text;
        if (RowPart *icon = line.icon(icons::Icon::Level, Look::SmallDim)) {
            icon->chosenIcon = choice ? choice->icon : QString();
            icon->toolTip = toolTip;
        }
        if (look == Attention::InWords) {
            if (RowPart *said = line.text(text, Look::SmallDim, room))
                said->toolTip = toolTip;
        }
    };
    if (session.isRenamed) {
        const QString text = texts::renamed(session);
        if (RowPart *icon = line.icon(icons::Icon::Edit, Look::SmallDim))
            icon->toolTip = text;
        // Half of the line at most, as what follows says more of the session now.
        if (look == Attention::InWords) {
            if (RowPart *said = line.text(text, Look::SmallDim, line.room() / 2))
                said->toolTip = text;
        }
    }
    // In words, the switches keep their room beside a long note.
    int beside = 0;
    for (const QString &id : session.switches)
        beside += line.iconSize() + 2 * RowLine::kGap +
                  line.textWidth(texts::switchName(choices, id), Look::SmallDim);
    if (session.attention) {
        const int room = line.room() - line.iconSize() - RowLine::kGap - beside;
        add(choices.levelOf(session.attention), texts::attention(choices, *session.attention, now),
            room);
    }
    for (const QString &id : session.switches)
        add(choices.switchOf(id), texts::switchName(choices, id), line.room());
}

QColor SessionParts::statusColor(const Session &session)
{
    using Kind = SessionStatus::Kind;
    const Kind kind = session.status.kind;
    // What does not count is not to stand out.
    if ((kind == Kind::NeedsYou || kind == Kind::Failed) && session.isLeftOut())
        return rowcolors::neutral;
    return colorOf(kind);
}

bool SessionParts::isBlocked(const Session &session)
{
    if (session.work && session.work->kind == WorkStatus::Kind::PullBlocked)
        return session.work->isLeft;
    return hasFailingChecks(session.forge); // such as of a tag
}

Symbol SessionParts::statusSymbol(const Session &session)
{
    return session.isSetAside()      ? Symbol::Square
           : session.needsApproval() ? Symbol::Lock
                                     : Symbol::Circle;
}

bool SessionParts::isBusy(const Session &session)
{
    return session.state == SessionState::Working && !session.stale && !session.stuck;
}

void SessionParts::addStatus(RowLine &line, const Session &session, Time now, AgentState state,
                             const SymbolLook &look, bool isBusy, Marks marks)
{
    const QString toolTip = statusToolTip(session, now);
    const Symbol symbol = statusSymbol(session);
    const bool isAside = session.isSetAside();
    using Mark = SymbolLook::Mark;
    // A circle alone does not say the status, so a label of it shows also when it says the same.
    const bool isAlsoInWords = !isAside && look.state == Mark::Symbol && look.status == Mark::Label;
    // Than the state, which then shows too.
    const bool saysMore = isAside || isAlsoInWords;
    // One that says the same as the state shows as that.
    const bool isAlone = (saysMore ? look.status : look.state) == Mark::Symbol;
    const bool isStateAlone = state == AgentState::Dot || look.state == Mark::Symbol;
    const auto addReported = [&] {
        if (!saysMore || marks == Marks::Status)
            return;
        // Set aside, or left out by its level, what it asks is not to stand out.
        const QColor reported = session.isLeftOut() && !SessionParts::isBusy(session) &&
                                        session.state != SessionState::Background
                                    ? rowcolors::neutral
                                : session.isSetAside() ? colorOf(session.state)
                                                       : colorOf(session.status.kind);
        const Symbol asked = session.needsApproval() ? Symbol::Lock : Symbol::Circle;
        if (RowPart *part = isStateAlone ? (isBusy ? line.busy(reported, dotSize(look))
                                                   : line.dot(reported, asked, dotSize(look)))
                            : isBusy     ? line.busyBadge(texts::state(session), reported)
                                         : line.badge(texts::state(session), reported, asked)) {
            part->isGuess = isAlsoInWords && session.mayNeedInput() && !session.isLeftOut();
            part->isOutline = part->isGuess;
            part->toolTip = toolTip;
        }
    };
    const auto addOwn = [&] {
        if (marks == (saysMore ? Marks::State : Marks::Status))
            return;
        const QColor color = statusColor(session);
        const bool fades = isBusy && !saysMore; // the state's alone
        if (RowPart *part = isAlone ? (fades ? line.busy(color, dotSize(look))
                                             : line.dot(color, symbol, dotSize(look)))
                            : fades ? line.busyBadge(texts::status(session), color)
                            : session.surelyNeedsMe()
                                ? line.solidBadge(texts::status(session), rowcolors::urgent,
                                                  isAlsoInWords ? Symbol::Circle : symbol)
                                // One before it has the same symbol.
                                : line.badge(texts::status(session), color,
                                             isAlsoInWords ? Symbol::Circle : symbol)) {
            part->isGuess = session.mayNeedInput() && !session.isLeftOut();
            part->isOutline = isAlone && part->isGuess; // broken, as a badge's is
            part->toolTip = toolTip;
        }
    };

    // The symbols, the state's first, and then the labels.
    if (isStateAlone)
        addReported();
    if (isAlone)
        addOwn();
    if (!isAlone)
        addOwn();
    if (!isStateAlone)
        addReported();
}

QString SessionParts::troubleText(const WorkStatus &work)
{
    using Kind = WorkStatus::Kind;
    using Reason = WorkStatus::Reason;
    const QString pull = u'#' + work.pull.section(u'/', -1);
    switch (work.kind) {
    case Kind::PullBlocked:
        switch (work.reason) {
        case Reason::ChecksFailed:
            return tr("A check of %1 failed.").arg(pull);
        case Reason::Conflict:
            return tr("%1 has a conflict.").arg(pull);
        case Reason::ChangesRequested:
            return tr("Changes were requested on %1.").arg(pull);
        default:
            return tr("%1 is blocked.").arg(pull);
        }
    case Kind::ReadyToMerge:
        return tr("%1 is ready to merge.").arg(pull);
    case Kind::NotLanded:
        return work.reason == Reason::NotPushed
                   ? tr("%1 has work that is not pushed.").arg(work.branch)
                   : tr("%1 has work that no pull request has.").arg(work.branch);
    case Kind::Merged:
    case Kind::TagPassed:
    case Kind::Pushed:
    case Kind::Unknown:
        break;
    }
    return {};
}

QString SessionParts::askedLine(const Needs &needs)
{
    const QString asked = askedText(needs.reason, needs.message).simplified();
    return needs.questions > 1 && !asked.isEmpty()
               ? tr("%1 (1 of %2)").arg(asked, QString::number(needs.questions))
               : asked;
}

QString SessionParts::askedInFull(const Needs &needs)
{
    QStringList lines{askedLine(needs)};
    for (const QString &option : needs.options)
        lines.append(u"• "_s + option);
    return lines.join(u'\n');
}

QString SessionParts::failureLine(const Session &session, Time now)
{
    return session.state == SessionState::Error && session.failure
               ? failureText(*session.failure, now)
               : QString();
}

QString SessionParts::whyItCanWait()
{
    return tr("This can wait: its work goes on meanwhile.");
}

QString SessionParts::howKnown(const Session &session, Time now)
{
    // The names are the agent's own, so they stand as they are.
    if (session.mayNeedInput() && isSet(session.stateEventAt)) {
        const QString tool = session.needs ? session.needs->tool : QString();
        const QString event = u"%1 %2"_s.arg(session.stateEvent, tool).simplified();
        const auto silent = std::chrono::duration_cast<std::chrono::seconds>(session.stateSince -
                                                                             session.stateEventAt);
        return tr("%1 at %2, and nothing after it for %3")
            .arg(event.isEmpty() ? tr("a tool") : event, texts::moment(session.stateEventAt, now),
                 texts::silence(silent.count()));
    }
    switch (session.stateOrigin) {
    case EventOrigin::Text:
        return tr("Read from what it wrote last");
    case EventOrigin::Process:
        return tr("Known from the agent's process");
    case EventOrigin::Liveness:
        if (session.state == SessionState::Ended) {
            return isSet(session.stateEventAt)
                       ? tr("Its process was gone by then. It was last heard of at %1")
                             .arg(texts::moment(session.stateEventAt, now))
                       : tr("Its process ended");
        }
        return tr("Known from looking whether it is still there");
    case EventOrigin::Protocol:
        if (!session.stateEvent.isEmpty())
            return tr("Known from %1, over the agent's protocol").arg(session.stateEvent);
        break;
    case EventOrigin::NotSaid:
    case EventOrigin::Hook:
    case EventOrigin::Timer:
        break;
    }
    return session.stateEvent.isEmpty() ? QString() : tr("Known from %1").arg(session.stateEvent);
}

QStringList SessionParts::notReported(const Session &session)
{
    QStringList missing;
    if (!session.capabilities)
        return missing;
    const Capabilities &can = *session.capabilities;
    using Wait = Capabilities::Wait;
    if (can.approval == Wait::Inferred)
        missing << tr("waits for an approval (guessed from silence)");
    else if (can.approval == Wait::None)
        missing << tr("waits for an approval");
    if (can.question == Wait::Inferred)
        missing << tr("questions (guessed)");
    else if (can.question == Wait::None)
        missing << tr("questions");
    if (!can.subagents)
        missing << tr("subagents");
    if (!can.background)
        missing << tr("work that goes on after a turn");
    if (!can.sessionEnd)
        missing << tr("the end of a session");
    if (can.tokens == Capabilities::TokenUse::None)
        missing << tr("the use of tokens");
    if (!can.contextWindow)
        missing << tr("the context window");
    return missing;
}

QStringList SessionParts::unreadable(const Session &session)
{
    // The names are those of docs/protocol.md. One of a newer Watcher is shown as it is.
    static const QHash<QString, const char *> known{
        {u"tool_calls"_s, QT_TR_NOOP("its tools")},
        {u"task_list"_s, QT_TR_NOOP("the task list")},
        {u"question"_s, QT_TR_NOOP("its questions")},
        {u"pull_requests"_s, QT_TR_NOOP("its pull requests")},
        {u"app_link"_s, QT_TR_NOOP("the link to its app")},
        {u"remote_link"_s, QT_TR_NOOP("the link for other devices")},
        {u"tokens"_s, QT_TR_NOOP("the use of tokens")},
        {u"steps"_s, QT_TR_NOOP("broken off turns")},
        {u"account"_s, QT_TR_NOOP("its account")}};
    QStringList names;
    for (const QString &what : session.unreadable) {
        const char *name = known.value(what);
        names << (name ? tr(name) : what);
    }
    return names;
}

namespace
{

QStringList linesOf(const QList<Task> &tasks)
{
    QStringList lines;
    for (const Task &task : tasks) {
        const QChar mark = task.status == Task::Status::Completed    ? QChar(0x2713)
                           : task.status == Task::Status::Failed     ? QChar(0x2717)
                           : task.status == Task::Status::InProgress ? QChar(0x25B8)
                                                                     : QChar(0x2013);
        lines << mark + u' ' + task.text;
    }
    return lines;
}

// The whole list, then how old it is, and whether it may be out of date.
QString tasksToolTip(const Session &session, Time now)
{
    QStringList lines = linesOf(session.tasks);
    QStringList about;
    if (const QString outOfDate = SessionParts::tasksOutOfDate(session, now); !outOfDate.isEmpty())
        about << outOfDate;
    if (const QString age = SessionParts::tasksAge(session, now); !age.isEmpty())
        about << age + u'.';
    if (const QString left = SessionParts::tasksLeft(session, now); !left.isEmpty())
        about << left + u'.';
    if (!about.isEmpty())
        lines << QString() << about.join(u' ');
    return lines.join(u'\n');
}

// All that it reported.
QString reportToolTip(const Session &session, Time now)
{
    const Progress &progress = *session.progress;
    QStringList lines;
    if (!progress.goal.isEmpty())
        lines << SessionParts::tr("Goal: %1").arg(progress.goal);
    if (!progress.now.isEmpty())
        lines << SessionParts::tr("Now: %1").arg(progress.now);
    if (!progress.next.isEmpty())
        lines << SessionParts::tr("Next: %1").arg(progress.next);
    lines << linesOf(progress.steps);
    if (!lines.isEmpty())
        lines << QString();
    if (progress.percent)
        lines << SessionParts::tr("Progress: %1")
                     .arg(SessionParts::percent(*progress.percent, progress.isGuess));
    if (const auto left = session.reportedLeft(now)) {
        const ShownProgress shown{.left = left, .leftAfter = progress.after};
        lines << (shown.isOverdue()
                      ? SessionParts::tr("%1: the time that it said is over.")
                            .arg(texts::overdue(int(left->count())))
                      : SessionParts::tr("Time left: %1").arg(SessionParts::timeLeft(shown)));
        if (!shown.leftAfter.isEmpty())
            lines << SessionParts::leftStarts(shown.leftAfter);
    }
    lines << SessionParts::aboutReport(session, now);
    return lines.join(u'\n');
}

// When the next one comes, and when they end.
QString said(const std::optional<ReportSchedule> &schedule, Time now, const QString &isDue,
             const QString &comes, const QString &ends)
{
    QStringList said;
    if (schedule && schedule->due) {
        const auto left = std::chrono::duration_cast<std::chrono::seconds>(*schedule->due - now);
        said << (left <= std::chrono::seconds(0) ? isDue
                                                 : comes.arg(texts::timeLeft(int(left.count()))));
    }
    if (schedule && schedule->ends)
        said << ends.arg(texts::moment(*schedule->ends, now));
    return said.join(u' ');
}

// Of all that its line of progress is made from.
QString progressToolTip(const Session &session, const ShownProgress &shown, Time now)
{
    if (shown.isOfChecks())
        return SessionParts::goingChecksToolTip(session, shown, now);
    QStringList parts;
    if (shown.hasTasks())
        parts << tasksToolTip(session, now);
    if (shown.hasReport())
        parts << reportToolTip(session, now);
    if (shown.isLeftAtLeast)
        parts << SessionParts::checksLeftToolTip(*shown.left);
    return parts.join(u"\n\n"_s);
}

QString progressOf(const Session &session)
{
    return u"%1/%2"_s.arg(completedTasks(session.tasks)).arg(session.tasks.size());
}

} // namespace

QString SessionParts::tasksAge(const Session &session, Time now)
{
    if (session.tasks.isEmpty() || !isSet(session.tasksAt))
        return {};
    // Within a minute, or a little in the future by another computer's clock.
    if (now - session.tasksAt < std::chrono::minutes(1))
        return tr("Updated just now");
    const QString updated = texts::age(session.tasksAt, now);
    if (!isSet(session.tasksConfirmedAt))
        return tr("Updated %1 ago").arg(updated);
    if (now - session.tasksConfirmedAt < std::chrono::minutes(1))
        return tr("Updated %1 ago, confirmed just now").arg(updated);
    const QString confirmed = texts::age(session.tasksConfirmedAt, now);
    return confirmed == updated ? tr("Updated %1 ago").arg(updated)
                                : tr("Updated %1 ago, confirmed %2 ago").arg(updated, confirmed);
}

QString SessionParts::tasksLeft(const Session &session, Time now)
{
    const auto left = session.listLeft(now);
    if (!left)
        return {};
    const QString range = texts::rangeLeft(int(left->least.count()), int(left->most.count()));
    return (range.startsWith(u'<') ? tr("Its steps may end in less than %1, going by earlier lists")
                                   : tr("Its steps may end in about %1, going by earlier lists"))
        .arg(range.sliced(1));
}

QString SessionParts::tasksOutOfDate(const Session &session, Time now)
{
    if (!session.tasksMayBeOutOfDate())
        return {};
    return tr("Out of date? It was not updated after the context was compacted at %1.")
        .arg(texts::moment(session.compactedAt, now));
}

QString SessionParts::percent(int percent, bool isGuess)
{
    return isGuess ? tr("~%1%").arg(percent) : tr("%1%").arg(percent);
}

QColor SessionParts::progressColor(int percent, bool isOld)
{
    return isOld ? rowcolors::neutral : percent == 100 ? rowcolors::good : rowcolors::busy;
}

RowPart SessionParts::stepsBar(const ShownProgress &shown, bool isBusy, const StepsBarLook &look)
{
    const auto pale = [](QColor color, float alpha) {
        color.setAlphaF(alpha);
        return color;
    };
    const QColor &done = shown.isOld ? rowcolors::neutral : look.done;
    const QColor &current = shown.isOld          ? rowcolors::neutral
                            : shown.isOfChecks() ? rowcolors::attention
                                                 : rowcolors::busy;
    RowPart bar;
    bar.kind = RowPart::Kind::Steps;
    bar.isBusy = isBusy && !(shown.hasOwnShare() ? shown.isShareOld() : shown.isOld);
    for (const Task::Status step : shown.steps) {
        const QColor color = step == Task::Status::Completed    ? done
                             : step == Task::Status::InProgress ? pale(current, 0.5F)
                             : step == Task::Status::Failed && !shown.isOld
                                 ? rowcolors::bad
                                 : pale(rowcolors::neutral, 0.3F);
        bar.segments.emplace_back(color, 1);
    }
    bar.fill = current;
    for (qsizetype i = 0; i < shown.shares.size(); ++i) {
        const bool goesOn = shown.steps.at(i) == Task::Status::InProgress;
        bar.fills.push_back(goesOn ? shown.shares.at(i) / 100.0 : 0);
    }
    if (shown.hasOwnShare()) {
        bar.stepsHeight = look.heightUnder;
        bar.stepsGap = look.gap;
        bar.share = *shown.percent / 100.0;
        bar.color = progressColor(*shown.percent, shown.isShareOld());
    }
    return bar;
}

QString SessionParts::nextReport(const Session &session, Time now)
{
    return said(session.progressSchedule(now), now, tr("The next report is due."),
                tr("The next report is due in %1."), tr("The reports end at %1."));
}

QString SessionParts::nextSummary(const Session &session, Time now)
{
    return said(session.summarySchedule(now), now, tr("The next summary is due."),
                tr("The next summary is due in %1."), tr("The summaries end at %1."));
}

QString SessionParts::aboutReport(const Session &session, Time now)
{
    if (!session.progress)
        return {};
    QStringList said{now - session.progressAt < std::chrono::minutes(1)
                         ? tr("Reported just now.")
                         : tr("Reported %1 ago.").arg(texts::age(session.progressAt, now))};
    if (session.progress->isGuess)
        said << tr("The percentage is its own guess.");
    const Progress &progress = *session.progress;
    if (session.reportsAnotherCount())
        said << tr("It counted %1 of %2 done.").arg(progress.done).arg(progress.total);
    if (session.wasAskedSinceReport())
        said << tr("It was asked something else since.");
    if (const QString next = nextReport(session, now); !next.isEmpty())
        said << next;
    return said.join(u' ');
}

QString SessionParts::timeLeft(const ShownProgress &shown)
{
    if (!shown.left)
        return {};
    const int seconds = int(shown.left->count());
    if (!shown.leftAfter.isEmpty())
        return texts::waitLeft(seconds);
    if (shown.leftFrom)
        return texts::rangeLeft(int(shown.leftFrom->count()), seconds);
    return shown.isLeftAtLeast ? texts::leastLeft(seconds) : texts::timeLeft(seconds);
}

QString SessionParts::leftStarts(const QString &after)
{
    return after.isEmpty() ? QString() : tr("The time left starts after %1.").arg(after);
}

namespace
{

// A number of the progress as it is drawn, with no text when it is not there.
struct NumberText {
    QString text;
    Look look = Look::SmallStrong;
};

NumberText percentText(const ShownProgress &shown)
{
    if (!shown.percent || (!shown.steps.isEmpty() && !shown.hasOwnShare()))
        return {};
    return {SessionParts::percent(*shown.percent, shown.isGuess),
            shown.isShareOld() ? Look::SmallFaint : Look::SmallStrong};
}

NumberText countText(const ShownProgress &shown)
{
    if (shown.total <= 0)
        return {};
    return {u"%1/%2"_s.arg(shown.done).arg(shown.total),
            shown.isOld ? Look::SmallFaint : Look::SmallDim};
}

NumberText leftText(const ShownProgress &shown)
{
    return {SessionParts::timeLeft(shown),
            shown.isLeftOld() ? Look::SmallFaint : Look::SmallStrong};
}

} // namespace

bool SessionParts::hasProgressNumbers(const ShownProgress &shown)
{
    return !shown.steps.isEmpty() || shown.percent || shown.total > 0 || shown.left;
}

int SessionParts::ProgressNumbers::width() const
{
    int total = 0;
    for (const int one : {percent, count, left})
        total += one > 0 ? one + RowLine::kGap : 0;
    return std::max(0, total - RowLine::kGap);
}

void SessionParts::ProgressNumbers::widenTo(const ProgressNumbers &other)
{
    percent = std::max(percent, other.percent);
    count = std::max(count, other.count);
    left = std::max(left, other.left);
}

SessionParts::ProgressNumbers SessionParts::progressNumbers(const RowStyle &style,
                                                            const ShownProgress &shown)
{
    const auto widthOf = [&style](const NumberText &number) {
        return number.text.isEmpty() ? 0 : style.width(number.text, number.look);
    };
    return {.percent = widthOf(percentText(shown)),
            .count = widthOf(countText(shown)),
            .left = widthOf(leftText(shown))};
}

void SessionParts::addLeftAfter(RowLine &line, const ShownProgress &shown, const QString &toolTip)
{
    if (shown.leftAfter.isEmpty())
        return;
    // The step needs room too.
    if (RowPart *text =
            line.text(tr("after %1").arg(shown.leftAfter), Look::SmallDim, line.room() / 2))
        text->toolTip = toolTip;
}

void SessionParts::addStepText(RowLine &line, const Session &session, const ShownProgress &shown,
                               Time now, const QString &toolTip)
{
    const Look faint = Look::SmallFaint;
    // For how long it is at the step of its list, which may be long over, or how old its report is.
    const Task *step = shown.isStepReported ? nullptr : currentTask(session.tasks);
    const bool hasStart = step && isSet(step->startedAt);
    const QString lasts = shown.isStepReported ? texts::age(session.progressAt, now)
                          : shown.isOld        ? tr("out of date?")
                          : hasStart           ? texts::age(step->startedAt, now)
                                               : QString();
    const int beside = line.textWidth(lasts, faint) + RowLine::kGap;
    if (RowPart *text =
            line.text(shown.step, shown.isStepOld() ? faint : Look::Small, line.room() - beside))
        text->toolTip = toolTip;
    if (RowPart *text = line.text(lasts, faint)) {
        text->toolTip =
            shown.isStepReported ? tr("Reported at %1").arg(texts::fullMoment(session.progressAt))
            : shown.isOld        ? toolTip
                          : tr("This step began at %1").arg(texts::fullMoment(step->startedAt));
    }
}

void SessionParts::addProgressNumbers(RowLine &line, const ShownProgress &shown, bool showsWait,
                                      const QString &toolTip, const ProgressNumbers &places)
{
    // What follows starts after the place, however much of it this one takes.
    const auto add = [&](const NumberText &number, int place) {
        const int before = line.room();
        if (RowPart *text = line.text(number.text, number.look))
            text->toolTip = toolTip;
        if (place > 0)
            line.skip(std::max(0, place + RowLine::kGap - (before - line.room())));
    };
    add(percentText(shown), places.percent);
    add(countText(shown), places.count);
    const NumberText left = leftText(shown);
    // Whole or not at all.
    if (left.text.isEmpty() || line.room() < line.textWidth(left.text, left.look))
        return;
    if (RowPart *text = line.text(left.text, left.look)) {
        text->toolTip = toolTip;
        if (shown.isOverdue())
            text->color = rowcolors::late;
    }
    if (showsWait)
        addLeftAfter(line, shown, toolTip);
}

void SessionParts::addProgress(RowLine &line, const Session &session, const ShownProgress &shown,
                               Time now, const ProgressLook &look)
{
    const Task *step = shown.isStepReported ? nullptr : currentTask(session.tasks);
    const bool hasStart = step && isSet(step->startedAt);
    QString toolTip = look.toolTip.isEmpty() ? progressToolTip(session, shown, now) : look.toolTip;
    if (!look.showsStep && hasStart && !shown.isOld)
        toolTip += u"\n\n"_s + tr("At this step for %1").arg(texts::age(step->startedAt, now));
    const Look faint = Look::SmallFaint;
    if (!look.isColumn) {
        if (RowPart *icon = line.icon(icons::Icon::Tasks, faint))
            icon->toolTip = toolTip;
    }
    const int barWidth = std::max(kBarWidth, look.barWidth);
    const bool isBusy =
        shown.isOfChecks() ? areRunning(session.goingChecks(now), now) : look.isBusy;
    if (look.isRing) {
        // The share that the bar shows at once, and the steps are in the tooltip.
        const bool isCounted = !shown.steps.isEmpty() && !shown.hasOwnShare();
        if (!isCounted && !shown.percent) {
            line.skip(kRing + RowLine::kGap);
        } else if (RowPart *ring = line.shape(RowPart::Kind::Ring, kRing, kRing)) {
            const qreal share = !isCounted ? *shown.percent / 100.0
                                // Of checks also what is done of the pieces that go on.
                                : !shown.shares.isEmpty()
                                    ? std::accumulate(shown.shares.begin(), shown.shares.end(), 0) /
                                          (100.0 * qreal(shown.shares.size()))
                                    : shown.done / qreal(std::max(shown.total, 1));
            ring->share = std::clamp(share, 0.0, 1.0);
            ring->color =
                progressColor(int(ring->share * 100), isCounted ? shown.isOld : shown.isShareOld());
            ring->toolTip = toolTip;
        }
    } else if (!shown.steps.isEmpty()) {
        const int height = kBarHeight + (shown.hasOwnShare() ? kBarsGap + kStepsUnderHeight : 0);
        if (RowPart *bar = line.shape(RowPart::Kind::Steps, barWidth, height)) {
            const QRect place = bar->rect;
            *bar = stepsBar(
                shown, isBusy,
                {.done = rowcolors::busy, .heightUnder = kStepsUnderHeight, .gap = kBarsGap});
            bar->rect = place;
            bar->toolTip = toolTip;
        }
    } else if (shown.percent) {
        if (RowPart *bar = line.shape(RowPart::Kind::Meter, barWidth, kBarHeight)) {
            bar->share = *shown.percent / 100.0;
            bar->isBusy = isBusy && !shown.isShareOld();
            bar->color = progressColor(*shown.percent, shown.isShareOld());
            bar->toolTip = toolTip;
        }
    } else if (look.isColumn) {
        line.skip(barWidth + RowLine::kGap);
    }
    addProgressNumbers(line, shown, look.showsStep, toolTip, look.numbers);
    if (look.showsStep && !shown.isOfChecks())
        addStepText(line, session, shown, now, toolTip);
}

void SessionParts::addProgressStep(RowLine &line, const Session &session,
                                   const ShownProgress &shown, Time now)
{
    const QString toolTip = progressToolTip(session, shown, now);
    if (RowPart *icon = line.icon(icons::Icon::Tasks, Look::SmallFaint))
        icon->toolTip = toolTip;
    if (shown.left)
        addLeftAfter(line, shown, toolTip);
    addStepText(line, session, shown, now, toolTip);
}

std::optional<SessionParts::Tag> SessionParts::unfinishedTag(const Session &session, Time now)
{
    const auto shown = session.stoppedProgress(now);
    if (!shown)
        return std::nullopt;
    QString toolTip = (isOver(session.tasks) ? tr("Not all of its list worked out:")
                                             : tr("It stopped before its list was done:")) +
                      u'\n' + tasksToolTip(session, now);
    if (shown->isLeftAtLeast)
        toolTip += u"\n\n"_s + checksLeftToolTip(*shown->left);
    return Tag{
        .text = progressOf(session), .color = rowcolors::neutral, .toolTip = std::move(toolTip)};
}

std::optional<ShownProgress> SessionParts::unfinishedProgress(const Session &session, Time now)
{
    return session.stoppedProgress(now);
}

QString SessionParts::checksLeftToolTip(std::chrono::seconds left)
{
    if (left <= std::chrono::seconds(0))
        return tr("%1: its checks take longer than usual.")
            .arg(texts::overdue(int(left.count())));
    if (left < std::chrono::minutes(1))
        return tr("Less than a minute left for its checks.");
    return tr("At least %1 left: its checks still run.").arg(texts::duration(left.count()));
}

QString SessionParts::goingChecksToolTip(const Session &session, const ShownProgress &shown,
                                         Time now)
{
    QStringList lines{tr("CI: %1 of %2 jobs done").arg(shown.done).arg(shown.total)};
    Time polledAt{};
    const QList<Session::GoingChecks> going = session.goingChecks(now);
    for (const auto &[checks, polled] : going) {
        polledAt = isSet(polledAt) ? std::min(polledAt, polled) : polled;
        const bool areStages = checks->jobs.isEmpty();
        for (const Checks::Job &job : checks->pieces()) {
            const bool isRunning = job.state == "running"_L1;
            const QChar mark = job.state == "passed"_L1   ? QChar(0x2713)
                               : job.state == "failed"_L1 ? QChar(0x2717)
                               : isRunning                ? QChar(0x25B8)
                                                          : QChar(0x2013);
            QStringList said;
            if (isRunning && areStages) {
                said << tr("%1 of %2 jobs done").arg(job.stepsDone).arg(job.steps);
            } else if (isRunning && job.steps > 0) {
                // The one that goes on is the next after those that are done.
                const QString step =
                    tr("step %1 of %2").arg(std::min(job.stepsDone + 1, job.steps)).arg(job.steps);
                said << (job.step.isEmpty() ? step : job.step + ", "_L1 + step);
            }
            if (isRunning && isSet(job.startedAt))
                said << tr("for %1").arg(texts::age(job.startedAt, now));
            QString line = mark + u' ' + job.name;
            if (!said.isEmpty())
                line += ": "_L1 + said.join(" · "_L1);
            lines << line;
        }
    }
    if (shown.left)
        lines << QString()
              << (*shown.left <= std::chrono::seconds(0)
                      ? tr("%1: the jobs take longer than usual.")
                            .arg(texts::overdue(int(shown.left->count())))
                      : tr("Time left for all jobs: %1")
                            .arg(texts::timeLeft(int(shown.left->count()))));
    if (isSet(polledAt))
        lines << tr("Seen at %1").arg(texts::moment(polledAt, now));
    return lines.join(u'\n');
}

std::optional<SessionParts::Tag> SessionParts::progressTag(const Session &session, Time now)
{
    if (const auto unfinished = unfinishedTag(session, now))
        return unfinished;
    const auto shown = session.shownProgress(now);
    if (!shown || (shown->total <= 0 && !shown->percent))
        return std::nullopt;
    return Tag{.text = shown->total > 0 ? u"%1/%2"_s.arg(shown->done).arg(shown->total)
                                        : percent(*shown->percent, shown->isGuess),
               .color = rowcolors::neutral,
               .toolTip = progressToolTip(session, *shown, now)};
}

QString SessionParts::noTokens(const Session &session)
{
    return session.capabilities && session.capabilities->tokens == Capabilities::TokenUse::None
               ? tr("No use of tokens from %1").arg(texts::agent(session.agent))
               : QString();
}

QString SessionParts::noWindow(const Session &session)
{
    return session.capabilities && !session.capabilities->contextWindow
               ? tr("No context window from %1").arg(texts::agent(session.agent))
               : QString();
}

QString SessionParts::restToolTip(const Session &session, Time now)
{
    if (!isSet(session.stateSince))
        return texts::state(session);
    const qint64 seconds = std::max<qint64>(
        0, std::chrono::duration_cast<std::chrono::seconds>(now - session.stateSince).count());
    const bool isNew = seconds < 60;
    if (session.state == SessionState::Idle) {
        return isNew ? tr("Opened just now, no prompt yet")
                     : tr("Opened %1 ago, no prompt yet").arg(texts::duration(seconds));
    }
    const QString since = texts::moment(session.stateSince, now);
    QString text = isNew ? tr("Finished just now, at %1").arg(since)
                         : tr("Finished %1 ago, at %2").arg(texts::duration(seconds), since);
    if (session.times.worked > 0)
        text += u' ' + tr("(worked %1)").arg(texts::duration(session.times.worked));
    return text;
}

QString SessionParts::statusToolTip(const Session &session, Time now)
{
    const bool rests =
        session.state == SessionState::Idle || session.state == SessionState::Finished;
    const QString what = session.isSetAside() ? texts::state(session) : texts::status(session);
    QStringList lines{rests ? restToolTip(session, now)
                            : tr("%1 since %2").arg(what, texts::fullMoment(session.stateSince))};
    if (session.state == SessionState::Background) {
        if (const QString waits =
                texts::background(session.subagents, session.waitPr, session.background);
            !waits.isEmpty())
            lines[0] += u" · "_s + waits;
    }
    if (const QString failure = failureLine(session, now); !failure.isEmpty())
        lines[0] += u" · "_s + failure;
    if (session.state == SessionState::Finished && session.stopReason == "cancelled"_L1)
        lines[0] += u" · "_s + tr("You stopped it");
    if (session.isSetAside())
        lines.prepend(texts::status(session));
    // How its work stands is no part of the status, so only what it left is said here.
    if (session.work && session.work->isLeft) {
        if (const QString left = troubleText(*session.work); !left.isEmpty())
            lines << left;
    }
    if (session.isSetAside())
        lines << tr("It counts again when it asks something new.");
    if (session.state == SessionState::Finished && session.offersArchive) {
        lines << tr("It says that nothing is left to do, and offers to archive itself in %1.")
                     .arg(texts::app(session.agent));
    }
    if (session.state == SessionState::Unknown)
        lines << tr("Nothing has said yet what it is doing.");
    if (session.state == SessionState::Finished && session.capabilities &&
        !session.capabilities->background) {
        lines << tr("%1 does not say whether a command of it still runs.")
                     .arg(texts::agent(session.agent));
    }
    const QString known = howKnown(session, now);
    if (session.stateConfidence == Confidence::Inferred)
        lines << (known.isEmpty() ? tr("This is a guess.") : tr("This is a guess: %1").arg(known));
    else if (!known.isEmpty())
        lines << known;
    return lines.join(u'\n');
}

QColor SessionParts::contextColor(const Tokens &tokens)
{
    const qint64 percent = tokens.window > 0 ? tokens.context * 100 / tokens.window : 0;
    return percent >= 90   ? rowcolors::bad
           : percent >= 80 ? rowcolors::attention
                           : rowcolors::neutral;
}

bool SessionParts::isContextHigh(const Session &session)
{
    return session.tokens && contextColor(*session.tokens) != rowcolors::neutral;
}

QString SessionParts::tokensToolTip(const Session &session, Time now)
{
    if (!session.tokens)
        return noTokens(session);
    const Tokens &tokens = *session.tokens;
    const QLocale locale;
    QStringList lines;
    if (tokens.window > 0) {
        lines << tr("Context: %1 of %2 tokens (%3)")
                     .arg(locale.toString(tokens.context), locale.toString(tokens.window),
                          texts::percent(tokens.context, tokens.window));
    } else {
        lines << tr("Context: %1 tokens").arg(locale.toString(tokens.context));
        if (const QString none = noWindow(session); !none.isEmpty())
            lines << none;
    }
    lines << tr("Used so far, subagents included: input %1, cache writes %2, cache reads %3, "
                "output %4")
                 .arg(texts::count(tokens.input), texts::count(tokens.cacheWrite),
                      texts::count(tokens.cacheRead), texts::count(tokens.output));
    if (!tokens.model.isEmpty())
        lines << tr("Model: %1").arg(texts::model(tokens));
    if (const QString note = texts::cacheNote(session, now); !note.isEmpty())
        lines << note;
    return lines.join(u'\n');
}

QString SessionParts::timesToolTip(const WorkTimes &times)
{
    return tr("Working: %1\nWaiting on me: %2\nIdle: %3")
        .arg(texts::duration(times.worked), texts::duration(times.waiting),
             texts::duration(times.idle));
}

QString SessionParts::checksToolTip(const Checks &checks, Time polledAt, Time now)
{
    QStringList counts;
    if (checks.passed > 0)
        counts << tr("%1 passed").arg(checks.passed);
    if (checks.failed > 0)
        counts << tr("%1 failed").arg(checks.failed);
    if (checks.running > 0)
        counts << tr("%1 running").arg(checks.running);
    if (checks.queued > 0)
        counts << tr("%1 queued").arg(checks.queued);
    if (checks.skipped > 0)
        counts << tr("%1 skipped").arg(checks.skipped);
    QStringList lines{tr("Checks: %1").arg(counts.join(", "_L1))};
    for (const Checks::Failing &failing : checks.failing)
        lines << tr("Failed: %1").arg(failing.name);
    if (isSet(polledAt))
        lines << tr("Seen at %1").arg(texts::moment(polledAt, now));
    return lines.join(u'\n');
}

QString SessionParts::failingToolTip(const Session &session)
{
    QStringList names;
    const auto add = [&names](const std::optional<Checks> &checks) {
        if (!checks)
            return;
        for (const Checks::Failing &failing : checks->failing)
            names << failing.name;
    };
    for (const RepoStatus &repo : session.forge) {
        if (repo.commit && !repo.commit->isOnDefaultBranch)
            add(repo.commit->checks);
        for (const PullStatus &pull : repo.pulls) {
            if (pull.isOpen())
                add(pull.checks);
        }
        for (const TagStatus &tag : repo.tags)
            add(tag.checks);
    }
    return names.isEmpty() ? tr("A check failed") : tr("Failed: %1").arg(names.join(", "_L1));
}

} // namespace highraven
