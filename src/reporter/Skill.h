#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// The skill /highraven-summary (docs/reporter.md, "On demand"): it has a session write its own
// status and run our `summary` command with it.

struct SkillSetup {
    QString program;        // highraven-reporter, an absolute path
    QStringList dataOption; // AppPaths::arguments()
    QString account;        // the label, or empty
};

// `words` as a command line that Git Bash and PowerShell read alike: forward slashes, and single
// quotes where they are needed, which both take as they are. Nothing when a word has a single quote
// or a line break, which the two write differently.
std::optional<QString> sharedCommandLine(const QStringList &words);

// The SKILL.md. Empty, with a reason, when the command cannot be written for both shells.
QString skillText(const SkillSetup &setup, QString *error);

// Where it goes in one of Claude Code's config folders.
QString skillFile(const QString &configFolder);

// Writes it there. A file that someone else wrote is kept unless `force` says otherwise.
bool writeSkill(const QString &configFolder, const SkillSetup &setup, bool force, QString *error);

// Whether ours is there, and its text.
bool readSkill(const QString &configFolder, QString *text);

// Takes ours out. One that someone else wrote stays. On failure gives false and says why in
// `error`.
bool removeSkill(const QString &configFolder, QString *error);

} // namespace highraven
