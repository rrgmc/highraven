#pragma once

#include "watcher/AgentEvent.h"

#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// The skills of docs/watcher.md, "On demand", typed as /highraven-summary, and in Codex as
// $highraven-summary. The first two have a session reply with its own status, once or, where the
// agent can, at an interval. The third has it run `highraven-collector open`.
inline const QString kSummarySkill = QStringLiteral("highraven-summary");
inline const QString kProgressSkill = QStringLiteral("highraven-progress");
inline const QString kOpenSkill = QStringLiteral("highraven-open");
// Behind either of the first two: ends what an interval set up.
inline const QString kStopReports = QStringLiteral("stop");

// One of them, as a prompt or the agent itself runs it.
struct OurSkill {
    Report report = Report::None; // which its reply is, if any: none when it only ends a schedule
    bool isOurs = false;
    Report about = Report::None; // the same, also when it only ends a schedule
    bool ends = false;           // it only ends one
    int everySeconds = 0;        // the interval that it sets up, when it is understood
    int lastsSeconds = 0;        // and for how long, or 0 for no end that was named
};
OurSkill ourSkill(QStringView name, QStringView arguments);
// "/highraven-summary", alone or with more behind it.
OurSkill ourSkillIn(const QString &prompt);

struct SkillSetup {
    QString program;        // highraven-collector, an absolute path
    QStringList dataOption; // AppPaths::arguments()
    bool atIntervals;       // Agent::takesIntervals()
    QChar sign = u'/';      // Agent::skillSign()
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

// Where one goes in an agent's config folder.
QString skillFile(const QString &configFolder, const QString &name);

// Writes all of them there. A file that someone else wrote is kept unless `force` says otherwise,
// and then nothing is written.
bool writeSkills(const QString &configFolder, const SkillSetup &setup, bool force, QString *error);

// Whether ours are there: Outdated when one is missing or says something else, Foreign when someone
// else wrote one with such a name.
enum class SkillState { Absent, Outdated, Installed, Foreign };
SkillState skillState(const QString &configFolder, const SkillSetup &setup);

// Takes ours out. One that someone else wrote stays. On failure gives false and says why in
// `error`.
bool removeSkills(const QString &configFolder, QString *error);

} // namespace highraven
