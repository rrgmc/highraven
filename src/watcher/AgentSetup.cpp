#include "watcher/AgentSetup.h"

#include "platform/core/AppPaths.h"
#include "platform/core/ChildProcess.h"
#include "platform/core/Programs.h"
#include "watcher/Agent.h"
#include "watcher/Skill.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// The same folder can have two names, by a link or by its case.
void addOnce(QList<AgentFolder> &folders, const AgentFolder &folder)
{
    const QString real = QFileInfo(folder.path).canonicalFilePath();
    if (real.isEmpty())
        return; // gone
    for (const AgentFolder &known : std::as_const(folders)) {
        if (known.agent == folder.agent && (QFileInfo(known.path) == QFileInfo(folder.path) ||
                                            QFileInfo(known.path).canonicalFilePath() == real))
            return;
    }
    folders.append({folder.agent, QDir::cleanPath(folder.path)});
}

const Agent &agentOf(const AgentFolder &folder)
{
    const Agent *agent = agentNamed(folder.agent);
    Q_ASSERT(agent);
    return *agent;
}

SkillSetup skillFor(const AppPaths &paths, const AgentFolder &folder)
{
    return {.program = programFile(u"highraven-collector"_s),
            .dataOption = paths.arguments(),
            .atIntervals = agentOf(folder).takesIntervals(),
            .sign = agentOf(folder).skillSign()};
}

AgentHooks::Setup hookSetup(const AppPaths &paths)
{
    return {.hook = programFile(u"highraven-hook"_s),
            .dataOption = paths.arguments(),
            .collector = programFile(u"highraven-collector"_s)};
}

void add(AgentChange &all, const FileChange &one)
{
    all.changed = all.changed || one.changed;
    if (!one.backup.isEmpty())
        all.backups.append(one.backup);
    if (!one.error.isEmpty())
        all.error = one.error;
}

QString absolute(const AgentFolder &folder)
{
    return QFileInfo(folder.path).absoluteFilePath();
}

// Whether installing would change something beside the hooks. Not for what cannot be put in: a file
// of someone else, or skills whose command cannot be written.
bool arePartsDue(const AppPaths &paths, const AgentFolder &folder)
{
    using State = AgentHooks::State;
    const Agent &agent = agentOf(folder);
    const AgentHooks::Setup setup = hookSetup(paths);
    if (agent.isBesideOutdated(absolute(folder), setup))
        return true;
    if (agent.takesMod()) {
        const State mod = agent.modState(absolute(folder), setup);
        if (mod == State::Absent || mod == State::Outdated)
            return true;
    }
    if (!agent.takesSkill())
        return false;
    const SkillSetup skill = skillFor(paths, folder);
    const SkillState state = skillState(folder.path, skill);
    return (state == SkillState::Absent || state == SkillState::Outdated) &&
           !skillText(kSummarySkill, skill, nullptr).isEmpty();
}

} // namespace

QList<AgentFolder> findAgentFolders(const AppPaths &paths, const QString &home)
{
    QList<AgentFolder> folders;
    const QList<AgentFolder> noted = agentFolders(paths);
    const QList<const Agent *> agents = allAgents();
    for (const Agent *agent : agents) {
        const QStringList usual = agent->foldersIn(home);
        for (const QString &folder : usual)
            addOnce(folders, {agent->name(), folder});
        for (const AgentFolder &folder : noted) {
            if (folder.agent == agent->name())
                addOnce(folders, folder);
        }
    }
    return folders;
}

bool isChosenFolder(const AppPaths &paths, const AgentFolder &folder)
{
    // By their paths when one is missing: to QFileInfo all folders that are not there are the same.
    const auto isIt = [here = QFileInfo(folder.path)](const QString &path) {
        const QFileInfo other(path);
        if (here.exists() && other.exists())
            return other == here;
        return QDir::cleanPath(other.absoluteFilePath()) ==
               QDir::cleanPath(here.absoluteFilePath());
    };
    if (isIt(agentOf(folder).foldersIn(QDir::homePath()).value(0)))
        return true;
    const QList<AgentFolder> noted = agentFolders(paths);
    for (const AgentFolder &known : noted) {
        if (known.agent == folder.agent && isIt(known.path))
            return true;
    }
    // Such as settings that came from another computer, with the hooks in them.
    const AgentHooks::State state = hooksIn(paths, folder).state();
    return state == AgentHooks::State::Installed || state == AgentHooks::State::Outdated;
}

AgentHooks hooksIn(const AppPaths &paths, const AgentFolder &folder)
{
    return AgentHooks(agentOf(folder).hooks(), QFileInfo(folder.path).absoluteFilePath(),
                      hookSetup(paths));
}

AgentAccount lookAtAgentFolder(const AppPaths &paths, const AgentFolder &folder)
{
    using State = AgentHooks::State;
    AgentAccount found;
    found.folder = folder;
    found.hooks = hooksIn(paths, folder).state(&found.error);
    if (found.hooks == State::Installed && arePartsDue(paths, folder))
        found.hooks = State::Outdated;
    const State mod = agentOf(folder).modState(absolute(folder), hookSetup(paths));
    const SkillState skill = agentOf(folder).takesSkill()
                                 ? skillState(folder.path, skillFor(paths, folder))
                                 : SkillState::Absent;
    found.hasParts = mod == State::Installed || mod == State::Outdated ||
                     skill == SkillState::Installed || skill == SkillState::Outdated;
    return found;
}

AgentChange setUpAgentFolder(const AppPaths &paths, const AgentFolder &folder)
{
    AgentChange result;
    const Agent &agent = agentOf(folder);
    const AgentHooks::Setup setup = hookSetup(paths);
    if (!QFileInfo(setup.hook).isExecutable()) {
        result.error = u"the hook is missing: %1"_s.arg(QDir::toNativeSeparators(setup.hook));
        return result;
    }
    // First, so that none is forgotten.
    if (!noteAgentFolder(paths, folder, &result.error))
        return result;
    add(result, hooksIn(paths, folder).install());
    if (!result.error.isEmpty())
        return result;
    ChildCommand first;
    first.program = setup.hook;
    first.arguments = {u"--version"_s};
    first.limit = 10s;
    runChild(first); // whether this works changes nothing
    const FileChange beside = agent.installBeside(absolute(folder), setup);
    add(result, beside);
    if (!beside.error.isEmpty()) {
        result.error = u"The hooks are in, but %1 cannot say when an approval is open: %2"_s.arg(
            agent.title(), beside.error);
        return result;
    }
    if (const FileChange mod = agent.installMod(absolute(folder), setup); !mod.error.isEmpty())
        result.notes.append(u"The hooks are in, but the mod is not: %1."_s.arg(mod.error));
    if (QString why;
        agent.takesSkill() && !writeSkills(folder.path, skillFor(paths, folder), false, &why))
        result.notes.append(
            u"The hooks are in, but the commands for sessions are not: %1."_s.arg(why));
    if (QString why; agent.hasTaskSetting() && !agent.setKeepsTasks(folder.path, true, &why))
        result.notes.append(
            u"The hooks are in, but %1 did not take the setting for its list of tasks: %2."_s.arg(
                agent.title(), why));
    return result;
}

AgentChange clearAgentFolder(const AppPaths &paths, const AgentFolder &folder)
{
    AgentChange result;
    const Agent &agent = agentOf(folder);
    add(result, hooksIn(paths, folder).uninstall());
    // Also when the hooks could not be taken out: the program may be about to go.
    add(result, agent.uninstallBeside(absolute(folder), hookSetup(paths)));
    add(result, agent.uninstallMod(absolute(folder), hookSetup(paths)));
    if (QString why; agent.takesSkill() && !removeSkills(folder.path, &why))
        result.error = why;
    return result;
}

bool agentFoldersNeedALook(const AppPaths &paths, const QString &home)
{
    if (!QFile::exists(paths.agentFoldersFile()))
        return !findAgentFolders(paths, home).isEmpty();
    const QList<AgentFolder> folders = agentFolders(paths);
    return std::any_of(folders.begin(), folders.end(), [&](const AgentFolder &folder) {
        return agentNamed(folder.agent) &&
               lookAtAgentFolder(paths, folder).hooks == AgentHooks::State::Outdated;
    });
}

} // namespace highraven
