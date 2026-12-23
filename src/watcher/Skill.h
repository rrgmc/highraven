#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// The skills /highraven-summary and /highraven-progress (docs/watcher.md, "On demand"): they have a
// session reply with its own status, once or at an interval.

struct SkillSetup {
    QString program;        // highraven-collector, an absolute path
    QStringList dataOption; // AppPaths::arguments()
};

// `words` as a command line that Git Bash and PowerShell read alike: forward slashes, and single
// quotes where they are needed, which both take as they are. Nothing when a word has a single quote
// or a line break, which the two write differently.
std::optional<QString> sharedCommandLine(const QStringList &words);

// Their names, which are those of their folders.
QStringList ourSkills();

// The SKILL.md of one of them. Empty, with a reason, when the command cannot be written for both
// shells.
QString skillText(const QString &name, const SkillSetup &setup, QString *error);

// Where one goes in one of Claude Code's config folders.
QString skillFile(const QString &configFolder, const QString &name);

// Writes all of them there. A file that someone else wrote is kept unless `force` says otherwise,
// and then nothing is written.
bool writeSkills(const QString &configFolder, const SkillSetup &setup, bool force, QString *error);

// Whether ours are there: Outdated when one is missing or says something else.
enum class SkillState { Absent, Outdated, Installed };
SkillState skillState(const QString &configFolder, const SkillSetup &setup);

// Takes ours out. One that someone else wrote stays. On failure gives false and says why in
// `error`.
bool removeSkills(const QString &configFolder, QString *error);

} // namespace highraven
