#pragma once

#include "protocol/Session.h"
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
    // The main checkout is not, while the session works in a worktree of it. Active leaves out the
    // pull requests that are old news: over for a day, or not known of for three, since the session
    // last linked them. Places are those that it worked in, with nothing of their pull requests
    // and checks.
    enum class Repos { Active, All, Places };
    // How many lines its repositories take.
    static int repoLines(const Session &session, Repos which, Time now);
    // One of them: `shop · fix-login`, then each pull request's chip, its review, and the bar of
    // its checks.
    static void addRepoLine(RowLine &line, const Session &session, Repos which, int index,
                            Time now);

    // Beside a title, in place of those lines: the chips of the pull requests that are not over, or
    // else of one that is, and "+2" for the others. Then the tags and commits whose checks run or
    // failed.
    static void addPulls(RowLine &line, const Session &session, Time now);
    static int pullsWidth(const Session &session, Time now, const RowStyle &style);

    // What stands beside a title.
    struct Tag {
        QString text;
        QColor colour;
        QString toolTip;
        bool isItalic = false;
    };
    // "possibly stuck", "checks failing", "stale", "archived".
    static std::vector<Tag> tagsOf(const Session &session);
    // Italic when it comes from the project's default.
    static Tag categoryTag(const SessionCategory &category);
    static void addTag(RowLine &line, const Tag &tag);
    // Its status, "PR blocked" in its colour, or "May need you" in a broken outline. Then the state
    // that the agent reported, when that says something else: a badge, or only a dot. What `look`
    // asks for is a symbol alone. A status that says the same as the state counts as the state.
    // Symbols go before labels, and the state's before all.
    enum class AgentState { Badge, Dot };
    // With `isBusy`, a ring turns where the state is.
    static void addStatus(RowLine &line, const Session &session, Time now, AgentState state,
                          const SymbolLook &look = {}, bool isBusy = false);
    // Whether it does something now, as far as is known.
    static bool isBusy(const Session &session);
    // The trouble of its pull requests that waits beside the status while it is at work
    // (Session::statusAfterWork): a badge in an outline of its colour, or the outline of a square.
    static void addAfterWork(RowLine &line, const Session &session, Time now, AgentState state,
                             const SymbolLook &look = {});
    static QColor statusColour(const Session &session);
    // A circle when the status says only the state, else a square.
    static Symbol statusSymbol(const Session &session);
    // Whether the red edge of a blocked pull request is drawn: only when that is the status.
    static bool isBlocked(const Session &session);

    // The status with its reason, and the state that the agent reported.
    static QString statusToolTip(const Session &session, Time now);
    // What the trouble is and why it waits: "#123 has a conflict. The session is still at work and
    // may fix it. …"
    static QString afterWorkToolTip(const Session &session, Time now);
    // "#123 has a conflict.": what a pull request or a branch waits for. Empty for any other
    // status.
    static QString troubleText(const SessionStatus &status);
    // Of a trouble that is the status: "#123 has a conflict. The session stopped 3 min ago and
    // left it." Empty otherwise.
    static QString leftToolTip(const Session &session, Time now);
    // Of an idle session: "Idle for 25 min, since its last reply at 14:02 (worked 40 min)", or
    // "Opened 5 min ago, no prompt yet".
    static QString idleToolTip(const Session &session, Time now);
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

    // A bar with "87%", when that is known, "7/8", the step that it works on, and for how long or
    // how old: from its agent's list of tasks or from what it reported (Session::shownProgress()).
    // Greyed when that may no longer be true. "~60%" is a guess.
    // With `isBusy`, a ring turns before the step.
    static void addProgress(RowLine &line, const Session &session, const ShownProgress &shown,
                            Time now, bool isBusy = false);
    // "~60%".
    static QString percent(int percent, bool isGuess);
    static QColor progressColour(int percent, bool isOld);
    // "Reported 5 min ago", with why it may not be true. Empty without a report.
    static QString aboutReport(const Session &session, Time now);
    // Of one that stopped before its list was done: how far it came.
    static std::optional<Tag> unfinishedTag(const Session &session, Time now);
    // "Updated 3 h ago": when the agent last changed its list. Empty when that is not known.
    static QString tasksAge(const Session &session, Time now);
    // "Its steps may end in about 20 min": Session::timeLeft(). Empty when it cannot tell.
    static QString tasksLeft(const Session &session, Time now);
    // Why the list may be out of date, or empty when it is not (docs/protocol.md, "How old a list
    // of tasks is").
    static QString tasksOutOfDate(const Session &session, Time now);
    // "No context window from Antigravity", in place of a number that never comes. Empty when the
    // agent reports it, or did not say.
    static QString noTokens(const Session &session);
    static QString noWindow(const Session &session);
    // The context's numbers in full, the totals and the model.
    static QString tokensToolTip(const Session &session);
    static QString timesToolTip(const WorkTimes &times);
    static QString failingToolTip(const Session &session);

    // Amber from 80% of the window, red from 90%.
    static QColor contextColour(const Tokens &tokens);
    static QString checksToolTip(const Checks &checks, Time polledAt, Time now);
};

} // namespace highraven
