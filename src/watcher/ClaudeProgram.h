#pragma once

#include "platform/core/ChildProcess.h"

#include <QHash>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

struct CachedSession;
struct UsageCall;
enum class ListedSession;

// What `claude agents` and our mod call the state of a session.
ListedSession claudeSessionState(const QString &status);

// Running `claude -p` for a summary, or for how far a session is (docs/claude-code.md, "Running
// claude -p for a summary").

// The program: `configured` when that is set, else the one on the PATH, else where the installers
// put it. Empty, with a reason, when there is none.
QString findClaude(const QString &configured, const QProcessEnvironment &environment,
                   QString *error);
// The same for one system: the names to look for, best first, and the usual places.
QStringList claudeNames();
QStringList claudePlaces(const QProcessEnvironment &environment);

// The call for one summary, with the account of a session of Claude Code, and the usual one for
// another agent's.
std::optional<ChildCommand> summaryCommand(const QString &program, const QString &model,
                                           const CachedSession &session,
                                           const QProcessEnvironment &environment, QString *error);
// The same for how far the session is. progressIn() reads the answer (ProgressText.h).
std::optional<ChildCommand> progressCommand(const QString &program, const QString &model,
                                            const CachedSession &session,
                                            const QProcessEnvironment &environment, QString *error);
// What that reads: the same, with the list of tasks and the last report.
QByteArray progressInput(const CachedSession &session, const QDateTime &now);
// What the summary reads: the last prompts and the last reply.
QByteArray summaryInput(const CachedSession &session);
// The summary in its output: the first line with something in it, without local paths.
QString summaryIn(const QByteArray &output);

// The question how much of the plan is used, which costs no tokens (docs/claude-code.md, "The
// plan's limits"). ClaudeUsage.h reads the answer.
std::optional<ChildCommand> claudeUsageCommand(const UsageCall &call, QString *error);

// The question what the sessions of a config folder do (docs/claude-code.md, "The list of this
// computer's sessions"), and the answer by their IDs. Of what else it holds nothing is kept.
std::optional<ChildCommand> claudeSessionsCommand(const UsageCall &call, QString *error);
std::optional<QHash<QString, ListedSession>> claudeSessionsIn(const QByteArray &output);

// The question which account a config folder is signed in to; an empty one is the usual folder
// (docs/claude-code.md, "Accounts").
std::optional<ChildCommand> accountCommand(const QString &program, const QString &configFolder,
                                           const QProcessEnvironment &environment, QString *error);
struct ClaudeAccount {
    bool isSignedIn = false;
    QString email; // empty for a key in place of an account
    QString organization;
};
// Nothing for an answer that is not as it is known to be, and then `why` says what it lacks, never
// what is in it.
std::optional<ClaudeAccount> accountIn(const QByteArray &output, QString *why);

} // namespace highraven
