#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

struct ToolCall;

// Waits on CI that a session turns on: the forge goes on working after the turn has ended, so the
// session is not waiting for its user.
struct CiWait {
    // How it was turned on. To turn one kind off leaves the others.
    enum class Kind {
        AutoMerge,  // gh pr merge --auto, glab mr merge --auto-merge, or the agent's own tool
        Monitor,    // the agent's app watches the checks and repairs what fails
        MergeQueue, // gh pr merge into a merge queue
        Watch,      // a command left running that watches CI, and ends with it
    };

    Kind kind = Kind::AutoMerge;
    QString pullRequest; // as PullRequests.h gives it, or kUnknownPullRequest

    friend bool operator==(const CiWait &, const CiWait &) = default;
};

// A wait on a pull request that the call did not name. gh often says owner/repo#12 only.
inline const QString kUnknownPullRequest = QStringLiteral("ci");
// A wait on a run of CI that no pull request is known to hold, such as that of a pushed tag. The
// collector never ends it by what it polls.
inline const QString kRunOnly = QStringLiteral("run");

// The first pull request that the texts name, or kUnknownPullRequest.
QString firstPullRequest(const QStringList &texts);

struct CiWaitChange {
    bool on = false;
    CiWait wait;

    friend bool operator==(const CiWaitChange &, const CiWaitChange &) = default;
};

// The waits that a finished call turns on or off, in order.
QList<CiWaitChange> ciWaitChanges(const ToolCall &call);

// `waits` with the changes made, the newest last and at most five. To turn one off also ends the
// waits of its kind whose pull request is not known, and all of its kind when it names none itself.
QList<CiWait> withChanges(QList<CiWait> waits, const QList<CiWaitChange> &changes);

// What to say that the session waits for: the newest pull request that is known, else
// kUnknownPullRequest, else kRunOnly, or empty when it waits for nothing.
QString waitedFor(const QList<CiWait> &waits);

// The wait on CI of a command that is left running, when its end is the end of that wait: it
// watches a run or a pull request's checks (gh run watch, gh pr checks --watch, glab ci status
// --live, glab ci trace), or asks gh or glab in a loop or after a sleep. A server never ends, so
// any other command is no wait.
std::optional<CiWait> ciWatchOf(const QString &command);

} // namespace highraven
