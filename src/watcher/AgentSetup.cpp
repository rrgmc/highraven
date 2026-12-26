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
    return {.hook = programFile(u"highraven-hook"_s), .dataOption = paths.arguments()};
}

void add(HooksChange &all, const FileChange &one)
{
    all.changed = all.changed || one.changed;
    if (!one.backup.isEmpty())
        all.backups.append(one.backup);
    if (!one.error.isEmpty())
        all.error = one.error;
}

// After what was `done` already.
HooksChange installAgentMod(const AppPaths &paths, const AgentFolder &folder, HooksChange done)
{
    const FileChange mod =
        agentOf(folder).installMod(QFileInfo(folder.path).absoluteFilePath(), hookSetup(paths));
    add(done, mod);
    if (!mod.error.isEmpty())
        done.error = u"The hooks are in, but the mod is not: %1"_s.arg(mod.error);
    return done;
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

bool isBesideOutdated(const AppPaths &paths, const AgentFolder &folder)
{
    const Agent &agent = agentOf(folder);
    const QString path = QFileInfo(folder.path).absoluteFilePath();
    const AgentHooks::Setup setup = hookSetup(paths);
    return agent.isBesideOutdated(path, setup) ||
           agent.modState(path, setup) == AgentHooks::State::Outdated;
}

AgentAccount lookAtAgentFolder(const AppPaths &paths, const AgentFolder &folder)
{
    AgentAccount found;
    found.folder = folder;
    found.hooks = hooksIn(paths, folder).state(&found.error);
    if (found.hooks == AgentHooks::State::Installed && isBesideOutdated(paths, folder))
        found.hooks = AgentHooks::State::Outdated;
    const AgentHooks::State mod =
        agentOf(folder).modState(QFileInfo(folder.path).absoluteFilePath(), hookSetup(paths));
    found.hasMod = mod == AgentHooks::State::Installed || mod == AgentHooks::State::Outdated;
    if (!agentOf(folder).takesSkill())
        return found;
    const SkillState skill = skillState(folder.path, skillFor(paths, folder));
    found.hasSkill = skill != SkillState::Absent;
    if (skill == SkillState::Outdated && found.hooks == AgentHooks::State::Installed)
        found.hooks = AgentHooks::State::Outdated;
    return found;
}

HooksChange installAgentHooks(const AppPaths &paths, const AgentFolder &folder)
{
    HooksChange result;
    const QString hook = programFile(u"highraven-hook"_s);
    if (!QFileInfo(hook).isExecutable()) {
        result.error = u"the hook is missing: %1"_s.arg(QDir::toNativeSeparators(hook));
        return result;
    }
    // First, so that none is forgotten.
    if (!noteAgentFolder(paths, folder, &result.error))
        return result;
    add(result, hooksIn(paths, folder).install());
    if (result.error.isEmpty()) {
        ChildCommand first;
        first.program = hook;
        first.arguments = {u"--version"_s};
        first.limit = 10s;
        runChild(first); // whether this works changes nothing
        const Agent &agent = agentOf(folder);
        const FileChange beside =
            agent.installBeside(QFileInfo(folder.path).absoluteFilePath(), hookSetup(paths));
        add(result, beside);
        if (!beside.error.isEmpty())
            result.error =
                u"The hooks are in, but %1 cannot say when an approval is open: %2"_s.arg(
                    agent.title(), beside.error);
        if (result.error.isEmpty() &&
            agent.modState(QFileInfo(folder.path).absoluteFilePath(), hookSetup(paths)) ==
                AgentHooks::State::Outdated)
            return installAgentMod(paths, folder, result);
    }
    return result;
}

HooksChange installAgentMod(const AppPaths &paths, const AgentFolder &folder)
{
    return installAgentMod(paths, folder, {});
}

HooksChange uninstallAgentHooks(const AppPaths &paths, const AgentFolder &folder)
{
    HooksChange result;
    add(result, hooksIn(paths, folder).uninstall());
    // Also when the hooks could not be taken out: the program may be about to go.
    add(result, agentOf(folder).uninstallBeside(QFileInfo(folder.path).absoluteFilePath(),
                                                hookSetup(paths)));
    add(result,
        agentOf(folder).uninstallMod(QFileInfo(folder.path).absoluteFilePath(), hookSetup(paths)));
    return result;
}

bool setUpAgentFolder(const AppPaths &paths, const AgentFolder &folder, const AgentParts &parts,
                      QString *error)
{
    const SkillSetup skill = skillFor(paths, folder);
    // Before anything is written: a path that the skill cannot have stops all of it.
    if (parts.skill && skillText(kSummarySkill, skill, error).isEmpty())
        return false;
    const HooksChange result = installAgentHooks(paths, folder);
    if (!result.error.isEmpty()) {
        *error = result.error;
        return false;
    }
    const Agent &agent = agentOf(folder);
    const QString mod =
        parts.mod
            ? installAgentMod(paths, folder).error
            : agent.uninstallMod(QFileInfo(folder.path).absoluteFilePath(), hookSetup(paths)).error;
    if (!mod.isEmpty()) {
        *error = mod;
        return false;
    }
    if (QString why; parts.keepsTasks && agent.hasTaskSetting() &&
                     !agent.setKeepsTasks(folder.path, *parts.keepsTasks, &why)) {
        *error =
            u"The hooks are in, but %1 did not take the setting for its list of tasks: %2"_s.arg(
                agent.title(), why);
        return false;
    }
    if (!agent.takesSkill())
        return true;
    return parts.skill ? writeSkills(folder.path, skill, false, error)
                       : removeSkills(folder.path, error);
}

bool clearAgentFolder(const AppPaths &paths, const AgentFolder &folder, QString *error,
                      bool *changed)
{
    const HooksChange result = uninstallAgentHooks(paths, folder);
    if (changed)
        *changed = result.changed;
    if (!result.error.isEmpty()) {
        *error = result.error;
        return false;
    }
    return !agentOf(folder).takesSkill() || removeSkills(folder.path, error);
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
