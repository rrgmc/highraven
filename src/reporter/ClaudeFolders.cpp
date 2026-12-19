#include "reporter/ClaudeFolders.h"

#include "platform/core/AppPaths.h"
#include "platform/core/ChildProcess.h"
#include "platform/core/Programs.h"
#include "reporter/AgentFolders.h"
#include "reporter/Skill.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

ClaudeHooks hooksIn(const AppPaths &paths, const QString &folder, const QString &account)
{
    return ClaudeHooks(QFileInfo(folder).absoluteFilePath(),
                       {.hook = programFile(u"highraven-hook"_s),
                        .account = account,
                        .dataOption = paths.arguments()});
}

SkillSetup skillFor(const AppPaths &paths, const QString &account)
{
    return {.program = programFile(u"highraven-reporter"_s),
            .dataOption = paths.arguments(),
            .account = account};
}

// The same folder can have two names, by a link or by its case.
void addOnce(QStringList &folders, const QString &folder)
{
    const QString real = QFileInfo(folder).canonicalFilePath();
    if (real.isEmpty())
        return; // gone
    for (const QString &known : std::as_const(folders)) {
        if (QFileInfo(known) == QFileInfo(folder) || QFileInfo(known).canonicalFilePath() == real)
            return;
    }
    folders.append(QDir::cleanPath(folder));
}

} // namespace

bool looksLikeClaudeFolder(const QString &folder)
{
    for (const QString &name : {u"/projects"_s, u"/settings.json"_s, u"/.claude.json"_s}) {
        if (QFileInfo::exists(folder + name))
            return true;
    }
    return false;
}

QStringList findClaudeFolders(const AppPaths &paths, const QString &home)
{
    QStringList folders;
    addOnce(folders, home + u"/.claude"_s);
    const QDir::Filters filters = QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot;
    for (const QString &place : {home, home + u"/.config"_s}) {
        const QStringList names =
            QDir(place).entryList({u".claude*"_s, u"claude*"_s}, filters, QDir::Name);
        for (const QString &name : names) {
            if (looksLikeClaudeFolder(place + u'/' + name))
                addOnce(folders, place + u'/' + name);
        }
    }
    const QStringList known = agentFolders(paths);
    for (const QString &folder : known)
        addOnce(folders, folder);
    return folders;
}

ClaudeFolder lookAtClaudeFolder(const AppPaths &paths, const QString &folder)
{
    ClaudeFolder found;
    found.path = folder;
    found.account = hooksIn(paths, folder, {}).account();
    found.hooks = hooksIn(paths, folder, found.account).state(&found.error);
    QString skill;
    found.hasSkill = readSkill(folder, &skill);
    if (found.hasSkill && found.hooks == ClaudeHooks::State::Installed &&
        skill != skillText(skillFor(paths, found.account), nullptr))
        found.hooks = ClaudeHooks::State::Outdated;
    return found;
}

ClaudeHooks::Result installClaudeHooks(const AppPaths &paths, const QString &folder,
                                       const QString &account)
{
    ClaudeHooks::Result result;
    const QString hook = programFile(u"highraven-hook"_s);
    if (!QFileInfo(hook).isExecutable()) {
        result.error = u"the hook is missing: %1"_s.arg(QDir::toNativeSeparators(hook));
        return result;
    }
    // First, so that none is forgotten.
    if (!noteAgentFolder(paths, folder, &result.error))
        return result;
    result = hooksIn(paths, folder, account).install();
    if (result.error.isEmpty()) {
        ChildCommand first;
        first.program = hook;
        first.arguments = {u"--version"_s};
        first.limit = 10s;
        runChild(first); // whether this works changes nothing
    }
    return result;
}

bool setUpClaudeFolder(const AppPaths &paths, const QString &folder, const QString &account,
                       bool withSkill, QString *error)
{
    const SkillSetup skill = skillFor(paths, account);
    // Before anything is written: a label that the skill cannot have stops all of it.
    if (withSkill && skillText(skill, error).isEmpty())
        return false;
    const ClaudeHooks::Result result = installClaudeHooks(paths, folder, account);
    if (!result.error.isEmpty()) {
        *error = result.error;
        return false;
    }
    return withSkill ? writeSkill(folder, skill, false, error) : removeSkill(folder, error);
}

bool clearClaudeFolder(const AppPaths &paths, const QString &folder, QString *error, bool *changed)
{
    const ClaudeHooks::Result result = hooksIn(paths, folder, {}).uninstall();
    if (changed)
        *changed = result.changed;
    if (!result.error.isEmpty()) {
        *error = result.error;
        return false;
    }
    return removeSkill(folder, error);
}

bool claudeFoldersNeedALook(const AppPaths &paths, const QString &home)
{
    if (!QFile::exists(paths.agentFoldersFile()))
        return !findClaudeFolders(paths, home).isEmpty();
    const QStringList folders = agentFolders(paths);
    return std::any_of(folders.begin(), folders.end(), [&](const QString &folder) {
        return lookAtClaudeFolder(paths, folder).hooks == ClaudeHooks::State::Outdated;
    });
}

} // namespace highraven
