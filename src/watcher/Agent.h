#pragma once

#include "platform/core/ChildProcess.h"
#include "watcher/AgentEvent.h"
#include "watcher/AgentHooks.h"
#include "watcher/AgentUsage.h"
#include "watcher/SessionProcess.h"
#include "watcher/Transcript.h"

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

struct HandOver;

// What an agent's program says that one of its sessions does.
enum class ListedSession {
    Other, // idle, or a word that is not known
    Works,
    Waits // for me
};

// One kind of coding agent: what is its alone, behind one interface (docs/other-agents.md,
// "Watcher"). The rest of Watcher names no agent's hooks, tools, files or folders. There is one
// object for each, for as long as the program runs, and it keeps nothing between calls.
class Agent
{
public:
    virtual ~Agent() = default;

    // "claude", as --agent and the protocol write it.
    virtual QString name() const = 0;
    // "Claude Code", for people.
    virtual QString title() const = 0;

    // What a hook's input says. Nothing when that is nothing of a session.
    virtual std::optional<AgentEvent> read(const HandOver &handOver) const = 0;
    // The fields of a hook's input that name the event and the session. They are in all of them, so
    // without one the agent writes its hooks in another way now.
    struct HookFields {
        QLatin1StringView event;
        QLatin1StringView session;
    };
    virtual HookFields hookFields() const
    {
        return {QLatin1StringView("hook_event_name"), QLatin1StringView("session_id")};
    }
    // The process whose end is also the end of the session that a hook came from, out of those
    // above the hook. A wrong one ends a session that goes on, so where it is not sure there is
    // none.
    virtual SessionProcess process(const HandOver &handOver) const = 0;
    // What it can report of its sessions, where that is not everything.
    virtual std::optional<Capabilities> capabilities() const { return std::nullopt; }
    // Adds where the session can be opened from any computer, by its agent's ID for that; none with
    // an empty one.
    virtual void addRemoteLinks(Event &event, const QString &remoteSession) const;

    // How the transcripts that it keeps are read.
    virtual const TranscriptFormat &transcript() const = 0;

    // The project's name by its folder, when `folder`, which is clean, is in a worktree that the
    // agent made itself. Else empty.
    virtual QString projectOfWorktree(const QString &folder) const = 0;

    // The file that holds its hooks, and which ones we use.
    virtual const HooksFormat &hooks() const = 0;
    // What of ours goes into another of its settings files beside the hooks, where it has one:
    // whether it is not as it should be, and the two ways to change it. They leave alone what is
    // the user's own.
    virtual bool isBesideOutdated(const QString &, const AgentHooks::Setup &) const
    {
        return false;
    }
    virtual FileChange installBeside(const QString &, const AgentHooks::Setup &) const
    {
        return {};
    }
    virtual FileChange uninstallBeside(const QString &, const AgentHooks::Setup &) const
    {
        return {};
    }
    // Whether a part of ours can run inside its sessions, for what its hooks do not say
    // (docs/watcher.md, "The mod"). Then the others look at it, put it in or right, and take it
    // out. Unreadable is one that is not ours.
    virtual bool takesMod() const { return false; }
    virtual AgentHooks::State modState(const QString &, const AgentHooks::Setup &) const
    {
        return AgentHooks::State::Absent;
    }
    virtual FileChange installMod(const QString &, const AgentHooks::Setup &) const { return {}; }
    virtual FileChange uninstallMod(const QString &, const AgentHooks::Setup &) const { return {}; }
    // Its usual config folder below `home`, whether it is there or not, and the others beside it
    // that it has used, for other accounts.
    virtual QStringList foldersIn(const QString &home) const = 0;
    // Whether it has used a folder as its config folder. Not sure: a new one is empty.
    virtual bool hasUsed(const QString &folder) const = 0;
    // The one that it uses when nobody says which, for what is told no folder. Empty when the user
    // has to say.
    virtual QString usualFolder() const { return {}; }
    // What is left for the user to do once the hooks are in, for a dialog, or empty.
    virtual QString afterInstall() const { return {}; }
    // Asks the agent itself, within a limit, whether it runs the hooks that are in its folder.
    // Gives what there is to say of them, or an empty text when all is well or nothing to ask.
    virtual QString trust(const AgentHooks &) const { return {}; }
    // Whether it keeps a list of its tasks only when a setting of its own says so. Then the other
    // two ask the agent itself, within a limit, and only for a folder that it has used.
    virtual bool hasTaskSetting() const { return false; }
    // Nothing, with a reason, when it cannot say.
    virtual std::optional<bool> keepsTasks(const QString &, QString *) const { return true; }
    virtual bool setKeepsTasks(const QString &, bool, QString *) const { return true; }
    // Whether its program says how much of an account's plan is used (docs/watcher.md, "Account
    // usage"). Then the other two are the question, or why there is none, and what the output
    // means.
    virtual bool saysUsage() const { return false; }
    virtual std::optional<ChildCommand> usageCommand(const UsageCall &, QString *) const
    {
        return std::nullopt;
    }
    virtual UsageAnswer usageIn(const QByteArray &, Time) const { return {}; }
    // Whether its program lists the sessions of a config folder, with what each does. Then the
    // other two are the question, or why there is none, and what the output means: by the session's
    // ID, and nothing for an output that is no such list.
    virtual bool listsSessions() const { return false; }
    virtual std::optional<ChildCommand> sessionsCommand(const UsageCall &, QString *) const
    {
        return std::nullopt;
    }
    virtual std::optional<QHash<QString, ListedSession>> sessionsIn(const QByteArray &) const
    {
        return std::nullopt;
    }
    // Whether it notes in a file which sessions I archived in it, while its hooks say nothing of
    // that. Then the other gives when a session was archived, by its ID, or an invalid time when it
    // is not. That one reads files, and may be called in any thread.
    virtual bool notesArchives() const { return false; }
    virtual QDateTime archivedAt(const QString &) const { return {}; }
    // Whether its desktop app notes in a file of each session when I last selected it there, while
    // its hooks say nothing of that. Then the others give the folders in which such an app has its
    // data, the files there that can be a session's, by its link in the app, and what one of them
    // says: nothing when it is no such file. They may be called in any thread.
    struct Selection {
        QString session; // the agent's ID
        Time at{};
    };
    virtual bool notesSelections() const { return false; }
    virtual QStringList appPlaces() const { return {}; }
    virtual QStringList selectionFiles(const QStringList &, const QString &) const { return {}; }
    virtual std::optional<Selection> selectionIn(const QByteArray &) const { return std::nullopt; }
    // The title that the agent itself shows for a session, by its ID and its transcript, where a
    // file of its own has it before a hook says it, or no hook does. Asked in another thread.
    // Empty while there is none.
    virtual QString titleOf(const QString &, const QString &) const { return {}; }
    // The session that a command runs in, as the agent's shells say it, or empty.
    virtual QString sessionOfShell() const = 0;
    // Whether our skills, which have a session write its own summary or progress, work in it.
    virtual bool takesSkill() const { return false; }
    // What stands before a skill's name where it is typed.
    virtual QChar skillSign() const { return u'/'; }
    // Whether they can also go on at an interval there, which takes a scheduler of the agent's that
    // runs the skill again as a typed prompt does.
    virtual bool takesIntervals() const { return false; }
};

QList<const Agent *> allAgents();
// Null for a name that is none of them.
const Agent *agentNamed(const QString &name);

} // namespace highraven
