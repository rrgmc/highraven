#include "watcher/Skill.h"

#include "watcher/ProgressText.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// How a file of ours is known.
const QString kMark = QStringLiteral("Written by highraven-collector skill");

bool isOurs(const QString &text)
{
    return text.contains(kMark);
}

const QString kSummaryText = QStringLiteral(R"(---
name: %NAME%
description: Sends a short status of this session to the High Raven dashboard%OFTEN%. Use only when the user runs %SIGN%%NAME%%ASKS%.
%HINT%---
<!-- %MARK%. Running that again replaces this file, and edits here are lost then. -->
<!-- The command lines work in Git Bash and in PowerShell, the shells that %SHELLS% on Windows: forward slashes, and single quotes, which both take literally. -->

# Send this session's status to High Raven

Reply with a short status of this session and nothing else. It is read at a glance, so never write it as one long paragraph:

- The first line is one short sentence: what is being worked on and where it stands. Lists show little more than this line.
- When there is more to say, put each thing in a line of its own below it, which starts with `- `: a part that stands differently, what comes next, or what the session is waiting for. At most 6 such lines, a few words each, and 500 characters in all. When the first line says it all, send only that.

For example:

```
Moving the shop to the new checkout: 4 of 9 pages are done.
- Now: the address page, whose tests run
- Waiting for: the texts of the payment page
```

Plain text only: no other markdown, no secrets, no file contents, no local folder paths (name the project or file instead). Run no command and use no tool%EXCEPT%: High Raven takes the status from your reply.

%LIST%%QUESTION%%SCHEDULE%
## Link a pull request instead

When the user asks to link a pull or merge request to this session because High Raven does not show it (it sees only those that gh, glab, git push or a GitHub or GitLab tool printed), run this command once in place of the above, and reply with the line it printed. Put the full URL that the user gave in place of URL and keep the single quotes. Do not run it when that URL holds a quote or a space.

```
%COMMAND% link --pr 'URL'
```
%POWERSHELL%)");

const QString kProgressText = QStringLiteral(R"(---
name: %NAME%
description: Sends how far this session's work is to the High Raven dashboard%OFTEN%. Use only when the user runs %SIGN%%NAME%%ASKS%.
%HINT%---
<!-- %MARK%. Running that again replaces this file, and edits here are lost then. -->

# Send this session's progress to High Raven

Reply with one line in this form and nothing else:

```
65% · 13/20 · 45m left%EVERY_PART% · Accounts page
```

Keep this cheap: spend few tokens on it, and do not think it over for long. Go first by what you already know from this conversation. A little effort is fine when it makes the figures better, such as one or two quick commands with short output: the time now, or how far a test run, a build or a CI run is. Change nothing for it, wait for nothing, and run nothing that needs the user's approval. Roughly right is good enough. The time left matters most to the reader, so send it whenever work is left. The other parts are optional: send those that you have at hand and that make sense for this work, in this order, and leave out the others.

- `65%`: how much of the work that the user asked for is done, by time and not by steps: the time that it took so far, as a share of that and the time left together. After 2 hours with 40 minutes left it is 75%, also when 4 of 5 steps are done. Take the times from this conversation, such as how long commands and builds took, times of day, and the time between two reports, or from a quick look as above. Count waiting for a result, but neither a pause in which nothing ran nor a wait whose end nobody could know. When less time is left than in your last report, the figure is higher than it was there. With no such times, give a rough figure of your own, or leave it out when none comes to mind. All of it only when nothing is left.
- `13/20`: how many steps are done of how many, only of the list of tasks that you keep in this session. High Raven shows it beside that list, so never count anything else, such as branches, pull requests, files or checks. Leave it out when you keep no such list, or no longer know how it stands, as after the context was compacted.
- `45m left`: how long until all of it is done, such as `45m left` or `1h 30m left`. Work it out anew each time from the steps that are still to come, such as a build, a test run or a deployment, and never only take the minutes that went by off your last figure. Go by how long the same kind of step took before, in this session or in earlier work that you know of. Add nothing to be on the safe side. When nothing tells you, give a rough figure all the same, even one that may be far off. Leave it out only when nothing in this conversation gives you an idea of it, and when nothing is left.
  - A wait whose end can be known counts, such as a CI run or a merge queue. Take a quick look when you do not know it: how long it has run, and how long the same took before.
  - A wait whose end nobody can know does not count, such as one for a review, for a person who merges, or for an answer of the user. While you wait for such a thing, give only the time of the work that follows, and say what it waits for in a few words, as `45m left after !123 merges`. High Raven then lets the time stand still. Leave out such a wait that comes later too, without naming it.
%EVERY%- `Accounts page`: what you work on now, in a few words. When the time left covers much more than that, also say in a few words what comes after it, such as `Accounts page, then 6 more pages`: beside the current step alone, the time looks too long. When the time has an `after`, say here what the work after that wait is, and do not name the wait again.
  - While a test run, a build or another command that takes minutes goes on, also one in the background, name it here with how far it is, such as `desktop tests 120/250, then iOS`. Take one quick look for that at the last lines of its output, or of the log file that it writes to. When they have no count, name only the command. Write this count only here, and never in the place of `13/20`. When the command has not begun, as it waits for others to end, say that: `desktop tests waiting for another build`. When you no longer know what you started, as after the context was compacted, look once at what still runs in the background, and leave this out when that tells you nothing.

Plain text only: no list of the steps, no secrets, no file contents, no local folder paths (name the project or file instead). High Raven reads the line from your reply.

%LIST%%QUESTION%%MILESTONES%%SCHEDULE%)");

// The command prints only that it did it, or why not.
const QString kOpenText = QStringLiteral(R"(---
name: %NAME%
description: Opens the High Raven window on this computer with this session selected. Use only when the user runs %SIGN%%NAME%, or asks to show this session in High Raven.
---
<!-- %MARK%. Running that again replaces this file, and edits here are lost then. -->
<!-- The command line works in Git Bash and in PowerShell, the shells that %SHELLS% on Windows: forward slashes, and single quotes, which both take literally. -->

# Show this session in High Raven

Run this command once, as it is, and reply with only the line that it printed:

```
%COMMAND% open
```
%POWERSHELL%
It finds this session by itself and opens a window, so a sandbox can stop it. Then ask to run the same command outside the sandbox. When it fails in another way, reply with its error, and try nothing else.
)");

// Claude Code's own scheduler does it, so nothing runs when the session is closed.
const QString kScheduleText = QStringLiteral(R"(## At an interval, or stop

Only when the user gave an interval, such as `every 10 minutes`, or `stop`. Use the tools CronList, CronDelete and CronCreate for it, which may have to be loaded first, and no others but the command in step 3 and those for your list of tasks and for an open question:

1. Delete each scheduled task of this session whose prompt is `%SIGN%%NAME%`, `%SIGN%%NAME% forever` or `%SIGN%%NAME% stop`. Leave all others.
2. For an interval, create a recurring one whose prompt is exactly `%SIGN%%NAME%`, without the interval. Only when the user also wrote `forever`, the prompt is exactly `%SIGN%%NAME% forever`. The shortest interval is one minute.
3. Only when the user also gave a duration, such as `for 2 hours`: run the command `date` once for the time now, and create a second task that runs once, not recurring, when the duration is over. Its prompt is exactly `%SIGN%%NAME% stop`.
4. For an interval, reply as above, and do not mention the schedule: all of the reply is shown in High Raven. Only when it could not be set up, add one last line that says so.
5. For `stop`, reply only with whether there was one to stop. One that is paused counts, and does not go on later.

## When the work is done

Only when this skill was run as `%SIGN%%NAME%` with nothing after it, and nothing is left of the work that the user asked for: delete each scheduled task of this session whose prompt is exactly `%SIGN%%NAME%` or `%SIGN%%NAME% stop`, with CronList and CronDelete. Then reply as above, and do not mention the schedule. While a question of yours is still open, pause it instead, as the sections above say.

Work is left while a step is still to do, while something runs in the background, or while the work waits for a result or for an answer that it needs to go on. An offer to do more, which the user has not taken up, is not work that is left. Work that can only wait pauses the schedule, as said above. When you are not sure, leave the schedule as it is.
)");

// Between turns the desktop app shows the list of tasks only while subagents work, and only when the
// list was updated since the last prompt, which a report is too. Beginning the step that is already
// in progress counts as an update, and changes nothing.
const QString kListText = QStringLiteral(R"(## When you keep a list of tasks

The app hides that list when a report comes, until you update it again. So when a subagent of yours still runs, and the list that you keep with the tool `mcp__ccd_turn__update_plan` still has a step to do, call that tool once, just before your reply, with only the number of the step that is in progress, counted from 1, such as `{"start": 2}`. That shows the list again and changes nothing in it. Do not send the whole list for it, and do not mention it. Leave it out when no subagent runs, when you no longer know the list, as after the context was compacted, or when you called `mcp__ccd_turn__wrap_up` after you last updated it.

)");

// The desktop app takes the box with the question away as soon as another prompt comes. So the
// first scheduled report that finds one pauses the schedule: the next ones would do it again. One
// that finds only a wait without a known end pauses it too: the next ones would say the same.
const QString kQuestionText = QStringLiteral(R"(## When a question of yours is still open

This report is no answer to it. When your last turn before this report, or before several reports in a row, ended with a question in the app's next-step box (the tool `mcp__ccd_turn__wrap_up` with an `ask`), and the user has not answered it since, the box is gone from the chat now. So put it back: call that tool once more, before your reply, with the same `ask`, word for word, and the same answers and other fields. Then reply as above, and do not write the question in the reply. In any other case do not call that tool for a report.

Also pause the schedule then, before you put the box back, as each scheduled report would take the box away again.

## When the work can only wait

Pause the schedule too when all that is left waits for something whose end nobody can know, such as a review, a person who merges, another session or a word from the user: each report would say the same as the last one. Do not pause it while there is something that you can do, while a command or a subagent of yours runs in the background, or while the wait is one whose end can be known, such as a CI run or a merge queue. A command that only watches for the thing that you wait for does not count as work.

## Pausing the schedule

Only when this skill was run as `%SIGN%%NAME%` or `%SIGN%%NAME% forever` with nothing after it: look with CronList for the recurring task of this session with exactly that prompt, note its cron line, and delete it with CronDelete. Leave one for `stop`. With no such task there is nothing to pause. Reply as above, as one that runs at no interval, and do not mention the pause.

It goes on in the first turn that is not for a report and in which there is work that you can do, whether the user's prompt or something else began that turn. The first thing you do in that turn is to create the task again with CronCreate, recurring, with the same cron line and the same prompt. Then do the work, and do not mention it. A prompt that only has you wait on, such as `I will let you know`, or that only asks something, leaves it paused.%STILL% Do not create it when nothing is left to do, or when `%SIGN%%NAME% stop` or a new interval came meanwhile.

)");

// Any prompt of the user makes the last report out of date, and no other comes during a pause.
const QString kStillText = QStringLiteral(
    " That prompt made your last report out of date, so always end your reply to it with the report "
    "again, on a line of its own that starts with `High Raven:`, such as `High Raven: 65% · 45m "
    "left after !123 merges · Accounts page`.");

// A scheduled prompt waits until the turn that runs is over, so a long one would say nothing.
const QString kMilestoneText = QStringLiteral(R"(## At a milestone

This holds for all your work in this session while a scheduled task of it runs this skill, as no scheduled report comes while you work on something. When you reach a milestone, write one line on its own in your text, also between two tool calls, and go on with the work:

```
High Raven: 65% · 13/20 · 45m left · Accounts page
```

It has the same parts as above, without the interval. A milestone is a phase of the work that is finished, a pull request that was opened or merged, the start or the end of a test run or a build that takes minutes, or a time left that has changed a lot. A single step of a list of tasks is none. Except for such a start or end, write at most one such line every few minutes. Say nothing else about it, and stop with the schedule.

)");

// For an agent without one.
const QString kOnceText = QStringLiteral(R"(## An interval, or stop

There are none here. When the user gave an interval, such as `every 10 minutes`, reply as above once, and add one last line that says that it was sent only once. For `stop`, reply only that there is nothing to stop.

## When the user asked in other words

High Raven takes the reply only when the user typed `%SIGN%%NAME%` at the start of a prompt. When the user asked for the report in other words, send none, do not say that you sent one, and reply only that they can type `%SIGN%%NAME%` for it.
)");

struct Part {
    QLatin1StringView mark;
    QString text;
};

// What differs between an agent that can go on at an interval and one that cannot. Only the first
// tells us when it takes a skill by itself, so only there can the user ask in other words.
QList<Part> partsOf(const QString &name, bool atIntervals)
{
    const bool isProgress = name == kProgressSkill;
    if (!atIntervals) {
        return {{"%OFTEN%"_L1, {}},
                {"%ASKS%"_L1, isProgress ? QString()
                                         : u", or asks to link a pull request to this session in "
                                           "High Raven"_s},
                {"%HINT%"_L1, {}},
                {"%SHELLS%"_L1, u"agents use"_s},
                {"%EXCEPT%"_L1, {}},
                {"%EVERY_PART%"_L1, {}},
                {"%LIST%"_L1, {}},
                {"%QUESTION%"_L1, {}},
                {"%MILESTONES%"_L1, {}},
                {"%EVERY%"_L1, {}},
                {"%SCHEDULE%"_L1, kOnceText}};
    }
    return {
        {"%OFTEN%"_L1, u", once or at an interval"_s},
        {"%ASKS%"_L1, isProgress
                          ? u", or asks to send this session's progress to High Raven"_s
                          : u", or asks to send this session's status to High Raven, or to link a "
                            "pull request to this session there"_s},
        {"%HINT%"_L1,
         u"argument-hint: \"[every <interval> [for <duration> | forever] | stop]\"\n"_s},
        {"%SHELLS%"_L1, u"Claude Code uses"_s},
        {"%EXCEPT%"_L1, u", except those for your list of tasks, for an interval and for an open question"_s},
        {"%EVERY_PART%"_L1, u" · every 10m"_s},
        {"%LIST%"_L1, kListText},
        {"%QUESTION%"_L1, kQuestionText},
        {"%STILL%"_L1, isProgress ? kStillText : QString()}, // in the text of the one before
        {"%MILESTONES%"_L1, kMilestoneText},
        {"%EVERY%"_L1,
         u"- `every 10m`: the interval, only while a scheduled task of this session runs this "
         u"skill, "
         "also in the reply that sets it up, and not in the one that ends it. It is the one part "
         "that may tell of the schedule.\n"_s},
        {"%SCHEDULE%"_L1, kScheduleText}};
}

bool readOurs(const QString &path, QString *text)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    *text = QString::fromUtf8(file.readAll());
    return isOurs(*text);
}

} // namespace

std::optional<QString> sharedCommandLine(const QStringList &words)
{
    static const QRegularExpression plain(u"\\A[A-Za-z0-9_./:+=-]+\\z"_s);
    QStringList line;
    for (const QString &word : words) {
        if (plain.match(word).hasMatch())
            line.append(word);
        else if (word.contains(u'\'') || word.contains(u'\n') || word.contains(u'\r'))
            return std::nullopt;
        else
            line.append(u'\'' + word + u'\'');
    }
    return line.join(u' ');
}

OurSkill ourSkill(QStringView name, QStringView arguments)
{
    const Report report = name == kSummarySkill    ? Report::Summary
                          : name == kProgressSkill ? Report::Progress
                                                   : Report::None;
    const bool ends = arguments.trimmed().compare(kStopReports, Qt::CaseInsensitive) == 0;
    OurSkill skill{.report = ends ? Report::None : report,
                   .isOurs = report != Report::None || name == kOpenSkill,
                   .about = report,
                   .ends = ends};
    // "every 10 minutes for 2 hours", "every hour forever".
    static const QRegularExpression pattern(uR"(\bevery\s+(.+?)(?:\s+for\s+(?!ever\b)(.+))?\z)"_s,
                                            QRegularExpression::CaseInsensitiveOption);
    const auto found = pattern.matchView(arguments.trimmed());
    if (report == Report::None || !found.hasMatch())
        return skill;
    const auto secondsOf = [](const QString &text) {
        return reportTime(text.isEmpty() || text.front().isDigit() ? text : u"1 "_s + text)
            .value_or(0);
    };
    skill.everySeconds = secondsOf(found.captured(1));
    if (skill.everySeconds > 0)
        skill.lastsSeconds = secondsOf(found.captured(2));
    return skill;
}

OurSkill ourSkillIn(const QString &prompt)
{
    const QStringView text = QStringView(prompt).trimmed();
    if (!text.startsWith(u'/'))
        return {};
    const auto space =
        std::ranges::find_if(text, [](QChar character) { return character.isSpace(); });
    const qsizetype end = space - text.begin();
    return ourSkill(text.sliced(1, end - 1), text.sliced(end));
}

QStringList ourSkills()
{
    return {kSummarySkill, kProgressSkill, kOpenSkill};
}

QString skillText(const QString &name, const SkillSetup &setup, QString *error)
{
    QStringList words{setup.program};
    for (const QString &word : setup.dataOption)
        words.append(QDir::fromNativeSeparators(word));
    const auto command = sharedCommandLine(words);
    if (!command) {
        if (error)
            *error = u"a path with a quote in it cannot be written for both shells"_s;
        return {};
    }
    QString text = name == kProgressSkill ? kProgressText
                   : name == kOpenSkill   ? kOpenText
                                          : kSummaryText;
    for (const Part &part : partsOf(name, setup.atIntervals))
        text.replace(part.mark, part.text);
    text.replace("%SIGN%"_L1, setup.sign);
    text.replace("%NAME%"_L1, name);
    text.replace("%MARK%"_L1, kMark);
    text.replace("%COMMAND%"_L1, *command);
    // PowerShell takes a quoted path for a text unless it is told to run it.
    text.replace("%POWERSHELL%"_L1, command->startsWith(u'\'')
                                        ? u"\nIn PowerShell, put `& ` before the command.\n"_s
                                        : QString());
    return text;
}

QString skillFile(const QString &configFolder, const QString &name)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(configFolder)) + u"/skills/"_s + name +
           u"/SKILL.md"_s;
}

bool writeSkills(const QString &configFolder, const SkillSetup &setup, bool force, QString *error)
{
    const QStringList names = ourSkills();
    for (const QString &name : names) {
        if (skillText(name, setup, error).isEmpty())
            return false;
        const QString path = skillFile(configFolder, name);
        if (QString text; !force && QFileInfo::exists(path) && !readOurs(path, &text)) {
            if (error)
                *error = u"%1 was written by someone else; `skill --force` replaces it"_s.arg(
                    QDir::toNativeSeparators(path));
            return false;
        }
    }
    for (const QString &name : names) {
        const QString path = skillFile(configFolder, name);
        QSaveFile file(path);
        if (!QDir().mkpath(QFileInfo(path).path()) || !file.open(QIODevice::WriteOnly) ||
            file.write(skillText(name, setup, error).toUtf8()) < 0 || !file.commit()) {
            if (error)
                *error = u"%1: %2"_s.arg(QDir::toNativeSeparators(path), file.errorString());
            return false;
        }
    }
    return true;
}

SkillState skillState(const QString &configFolder, const SkillSetup &setup)
{
    const QStringList names = ourSkills();
    int there = 0;
    int current = 0;
    for (const QString &name : names) {
        const QString path = skillFile(configFolder, name);
        QString text;
        if (!readOurs(path, &text)) {
            if (QFileInfo::exists(path))
                return SkillState::Foreign;
            continue;
        }
        ++there;
        current += text == skillText(name, setup, nullptr) ? 1 : 0;
    }
    return there == 0                ? SkillState::Absent
           : current == names.size() ? SkillState::Installed
                                     : SkillState::Outdated;
}

bool removeSkills(const QString &configFolder, QString *error)
{
    bool isDone = true;
    const QStringList names = ourSkills();
    for (const QString &name : names) {
        const QString path = skillFile(configFolder, name);
        if (QString text; !readOurs(path, &text))
            continue;
        QFile file(path);
        if (!file.remove()) {
            if (error)
                *error = u"%1: %2"_s.arg(QDir::toNativeSeparators(path), file.errorString());
            isDone = false;
            continue;
        }
        QDir().rmdir(QFileInfo(path).path()); // only when nothing else is in it
    }
    return isDone;
}

} // namespace highraven
