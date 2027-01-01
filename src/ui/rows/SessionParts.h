#pragma once

#include "protocol/Attention.h"
#include "protocol/Notice.h"
#include "protocol/Session.h"
#include "ui/data/SessionLook.h"
#include "ui/data/SymbolLook.h"
#include "ui/rows/RowDrawing.h"

#include <QCoreApplication>
#include <QStringList>

#include <optional>
#include <vector>

namespace highraven
{

// The pieces of a session that more than one place shows: the session list and the details window.
class SessionParts
{
    Q_DECLARE_TR_FUNCTIONS(SessionParts)

public:
    // Which of a session's repositories. Active are the ones that it worked in since its last
    // prompt, else the one that it worked in last, and those with a pull request that is not over.
    // One that it only looked at is not, while it changes another, nor is the main checkout, while
    // it works in a worktree of it. Active leaves out the pull requests that are old news: over for
    // a day, or not known of for three, since the session last linked them.
    enum class Repos { Active, All };
    // What shows of them. Without the healthy pull requests, or any, only the repositories that it
    // works in have a line, and those with a problem while that shows.
    struct RepoLook {
        RepoLook(Repos repos = Repos::All) : which(repos) {} // implicit: all of what there is
        explicit RepoLook(const SessionLook &look);

        enum class Pulls { All, Problems, Hidden };
        Repos which;
        Pulls pulls = Pulls::All;
        bool showsPassedChecks = true; // also those that all passed
        bool problemsFirst = false;    // the pull requests with one, before the rest of a line
        // The branches of a repository that have nothing to show but their names share a line,
        // `shop · 5 branches`. Only a list does this.
        bool foldsQuiet = false;
        // Three or more pull requests that say the same share a chip, `9 merged`. Only a list does
        // this, in its lines and not beside a title.
        bool groupsPulls = false;
    };
    // How many lines its repositories take. The most important one is first (docs/design.md, "The
    // order of repositories").
    static int repoLines(const Session &session, const RepoLook &look, Time now);
    // With at most so many lines: those that show, with the ones that have a problem first, and
    // those that are only counted.
    struct RepoPick {
        std::vector<int> shown;
        std::vector<int> rest;
    };
    static RepoPick pickRepos(const Session &session, const RepoLook &look, int most, Time now);
    // One of them: `shop · fix-login`, then each pull request's chip, its review, and the bar of
    // its checks, then the tags and the branch's own checks. Those whose checks run are before the
    // others. The name is faint for one that the session is not busy
    // with. Then "+5 more" for the `rest`, which says so when one of them has a problem. Folded
    // branches count one by one.
    static void addRepoLine(RowLine &line, const Session &session, const RepoLook &look, int index,
                            Time now, const std::vector<int> &rest = {});

    // All of them for the details: a heading for each repository, and under it a line for each pull
    // request, with its title, and for each tag. Of those that are not open only the newest few,
    // unless it `showsOlder`.
    static void addReposInFull(RowDrawing &drawing, const RowStyle &style, int width,
                               const Session &session, bool showsOlder, Time now);
    static int olderPulls(const Session &session, Time now); // how many that leaves out

    // Beside a title, in place of those lines: the chips of the pull requests that are not over, or
    // else of one that is, and "+2" for the others. Then the tags and commits whose checks failed.
    // Those whose checks run are before all.
    static void addPulls(RowLine &line, const Session &session, const RepoLook &look, Time now);
    static bool hasPulls(const Session &session, const RepoLook &look, Time now);
    static int pullsWidth(const Session &session, const RepoLook &look, Time now,
                          const RowStyle &style);

    // All of them in one line: one bar for the checks of all with the share that is done, `3 open`,
    // `#12` for a state that only one has, how many have a conflict and the like, and last
    // `9 merged`. The checks of tags and commits that run or failed are in the bar too.
    static void addPullsSummary(RowLine &line, const Session &session, Time now);
    static bool hasPullsSummary(const Session &session, Time now);
    // The bars of checks that run move, also where they are the progress of a session. Not while
    // the collector does not answer: nobody knows then whether they still run.
    static void stopChecks(RowDrawing &drawing);

    // What stands beside a title.
    struct Tag {
        QString text;
        QColor color;
        QString toolTip;
        bool isItalic = false;
    };
    // "possibly stuck", "checks failing", "stale", "archived".
    static std::vector<Tag> tagsOf(const Session &session);
    // "ready to merge" or "merged", of a finished session (workBadge()).
    static std::optional<Tag> workTag(const Session &session);
    // Italic when it comes from the project's default.
    static Tag categoryTag(const SessionCategory &category);
    static void addTag(RowLine &line, const Tag &tag);
    // The icons of what I said of it by hand: its level, with the note and the age in the tooltip,
    // and each switch that is on. A plain one where this version does not have the icon.
    enum class Attention { Icons, InWords }; // with the text of the tooltip beside each icon
    static void addAttention(RowLine &line, const Session &session, const AttentionChoices &choices,
                             Time now, Attention look = Attention::Icons);
    // The bell of a session that sent this notification a short while ago.
    static void addNotice(RowLine &line, const Notice &notice);
    static int attentionWidth(const RowLine &line, const Session &session);
    // "On Hold for 12 days: waits for the design team", and under it what the level does. Empty for
    // the default level.
    static QString attentionToolTip(const Session &session, const AttentionChoices &choices,
                                    Time now);
    // Its status in its color, such as "Finished", or "May need you" in a broken outline. For one
    // that I set aside, then also the state that the agent reported: a badge, or only a dot. What
    // `look` asks for is a symbol alone, or nothing. Any other status counts as the state, but
    // shows as the status where the state is hidden, and as a label beside a state that is a
    // symbol. Symbols go before labels, and the state's before all.
    enum class AgentState { Badge, Dot };
    // Which of them, where they are on two lines. A status that is left out, as the state says the
    // same, is on neither.
    enum class Marks { Both, State, Status };
    // With `isBusy`, a dot fades where the state is.
    static void addStatus(RowLine &line, const Session &session, Time now, AgentState state,
                          const SymbolLook &look = {}, bool isBusy = false,
                          Marks marks = Marks::Both);
    // Whether it does something now, as far as is known.
    static bool isBusy(const Session &session);
    static QColor statusColor(const Session &session);
    // A circle, or a square for one that I set aside, whose state says more.
    static Symbol statusSymbol(const Session &session);
    // Whether the red edge of a blocked pull request is drawn: only once the session left it so.
    static bool isBlocked(const Session &session);

    // How long it is so, and what its pull requests or branch wait for since it stopped.
    static QString statusToolTip(const Session &session, Time now);
    // "#123 has a conflict.": what a pull request or a branch waits for. Empty for a merged one.
    static QString troubleText(const WorkStatus &work);
    // Of a session that rests: "Finished 25 min ago, at 14:02 (worked 40 min)", or "Opened 5 min
    // ago, no prompt yet".
    static QString restToolTip(const Session &session, Time now);
    // What it asks, in one line, and with the answers to choose from. Empty for an approval.
    static QString askedLine(const Needs &needs);
    static QString askedInFull(const Needs &needs);
    // Why its last turn failed: "5-hour limit, resets at 07:00". Empty when it did not, or when it
    // is not known.
    static QString failureLine(const Session &session, Time now);
    // Of a question that the session goes on without.
    static QString whyItCanWait();
    // Why the state is thought to be so: "Known from Stop", or what a guess is made from.
    static QString howKnown(const Session &session, Time now);
    // What its agent cannot report, in words: "the context window". Empty when it never said.
    static QStringList notReported(const Session &session);
    // What Watcher cannot read of it, in words: "the task list". Empty when all is well.
    static QStringList unreadable(const Session &session);

    // A bar with "87%", when that is known, "7/8", "~45 min" for the time left, the step that it
    // works on, and for how long or how old: from its agent's list of tasks or from what it
    // reported, or both (Session::shownProgress()). The percentage and the time left are
    // semibold: they are what I look for. Grayed when that may no longer be true. "~60%"
    // is a guess. A bar with a piece for each step is under a whole one for such a guess, and
    // has no percentage that was counted: the pieces tell it.
    static constexpr int kRing = 12;
    static constexpr int kLeastBar = 56; // and the usual one
    // How wide the percentage, the count and the time left are, 0 for one that is not there. Of
    // several rows each is that of the widest, so that they line up.
    struct ProgressNumbers {
        int percent = 0;
        int count = 0;
        int left = 0;

        int width() const; // of all, with the gaps between them
        void widenTo(const ProgressNumbers &other);
    };
    struct ProgressLook {
        bool isBusy = false;   // a light band glides along the bar
        bool showsStep = true; // else only the bar and the numbers, and the tooltip has the rest
        int barWidth = 0;      // 0 is the usual one, which is also the least
        // In a column of a list: without the icon, and the numbers have their place also when there
        // is no bar.
        bool isColumn = false;
        bool isRing = false;  // in the column: a ring of kRing in place of the bar
        QString toolTip = {}; // in place of its own
        // The place of each number, also of one that this row does not have. Without them the
        // numbers follow each other.
        ProgressNumbers numbers = {};
    };
    // Whether the line has more than a step to say.
    static bool hasProgressNumbers(const ShownProgress &shown);
    // What the numbers take, without the step.
    static ProgressNumbers progressNumbers(const RowStyle &style, const ShownProgress &shown);
    // "~45 min", ">28 min" when more work may follow, or "∞ + 45 min" when it begins after a wait
    // that nobody knows the end of. Empty when it is not known.
    static QString timeLeft(const ShownProgress &shown);
    // "The time left starts after !123 merges." Empty when it runs already.
    static QString leftStarts(const QString &after);
    static void addProgress(RowLine &line, const Session &session, const ShownProgress &shown,
                            Time now, const ProgressLook &look);
    // The rest of it, on a line of its own: what the time left waits for, the step, and for how
    // long.
    static void addProgressStep(RowLine &line, const Session &session, const ShownProgress &shown,
                                Time now);
    // The percentage, the count and the time left, each only when it is known. With `places` each
    // starts where it does in the other rows.
    static void addProgressNumbers(RowLine &line, const ShownProgress &shown, bool showsWait,
                                   const QString &toolTip, const ProgressNumbers &places);
    // "after !123 merges", when the time left waits for that.
    static void addLeftAfter(RowLine &line, const ShownProgress &shown, const QString &toolTip);
    // The step, and for how long it goes on or how old its report is.
    static void addStepText(RowLine &line, const Session &session, const ShownProgress &shown,
                            Time now, const QString &toolTip);
    // How steps are drawn, and where they are when they are under a bar.
    struct StepsBarLook {
        QColor done;
        int heightUnder = 0;
        int gap = 0; // between the two
    };
    // Of the kind Steps. `done` is done, pale blue what goes on, red what failed, gray the rest.
    // All are gray in a list that may be out of date. With a share of its own they are under a bar
    // of it. Of checks, a job that runs is orange, as in their own bar, and filled as far as it is.
    static RowPart stepsBar(const ShownProgress &shown, bool isBusy, const StepsBarLook &look);
    // "~60%".
    static QString percent(int percent, bool isGuess);
    static QColor progressColor(int percent, bool isOld);
    // "The next report is due in ~5 min. The reports end at 16:40." Empty for one that reports only
    // when it is asked. The same for its summaries.
    static QString nextReport(const Session &session, Time now);
    static QString nextSummary(const Session &session, Time now);
    // "Reported 5 min ago", with why it may not be true. Empty without a report.
    static QString aboutReport(const Session &session, Time now);
    // Of one that stopped before its list was done: how far it came.
    static std::optional<Tag> unfinishedTag(const Session &session, Time now);
    // The same as a bar and a count, in gray: Session::stoppedProgress().
    static std::optional<ShownProgress> unfinishedProgress(const Session &session, Time now);
    static QString checksLeftToolTip(std::chrono::seconds left);
    // "CI: 4 of 7 jobs done", with a line for each job: how far the ones that run are, and at which
    // step.
    static QString goingChecksToolTip(const Session &session, const ShownProgress &shown, Time now);
    // In place of the line of its progress: "4/6" or "~60%". None when it has no number.
    static std::optional<Tag> progressTag(const Session &session, Time now);
    // "Updated 3 h ago, confirmed 20 min ago": when the agent last changed its list, and last sent
    // it again as it was. Empty when the first is not known.
    static QString tasksAge(const Session &session, Time now);
    // "Its steps may end in about 20–60 min": Session::listLeft(). Empty when it cannot tell.
    static QString tasksLeft(const Session &session, Time now);
    // Why the list may be out of date, or empty when it is not (docs/protocol.md, "How old a list
    // of tasks is").
    static QString tasksOutOfDate(const Session &session, Time now);
    // "No context window from Antigravity", in place of a number that never comes. Empty when the
    // agent reports it, or did not say.
    static QString noTokens(const Session &session);
    static QString noWindow(const Session &session);
    // The context's numbers in full, the totals, the model and the cache.
    static QString tokensToolTip(const Session &session, Time now);
    static QString timesToolTip(const WorkTimes &times);
    static QString failingToolTip(const Session &session);

    // Amber from 80% of the window, red from 90%.
    static QColor contextColor(const Tokens &tokens);
    static bool isContextHigh(const Session &session); // from 80%
    static QString checksToolTip(const Checks &checks, Time polledAt, Time now);
};

} // namespace highraven
