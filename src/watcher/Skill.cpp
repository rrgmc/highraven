#include "watcher/Skill.h"

#include "watcher/ClaudeAdapter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// How a file of ours is known.
const QString kMark = QStringLiteral("Written by highraven-collector skill");
// And one that a version before 0.6.0 wrote.
const QString kOldMark = QStringLiteral("Written by highraven-reporter skill");

bool isOurs(const QString &text)
{
    return text.contains(kMark) || text.contains(kOldMark);
}

const QString kText = QStringLiteral(R"(---
name: %NAME%
description: Sends a one- or two-line status of this session to the High Raven dashboard. Use only when the user runs /%NAME%, or asks to send this session's status to High Raven, or to link a pull request to this session there.
---
<!-- %MARK%. Running that again replaces this file, and edits here are lost then. -->
<!-- The command lines work in Git Bash and in PowerShell, the shells that Claude Code uses on Windows: forward slashes, and single quotes, which both take literally. -->

# Send this session's status to High Raven

Reply with one or two short lines about this session and nothing else: what is being worked on, where it stands, and what it is waiting for, if anything. Plain text only: no secrets, no file contents, no local folder paths (name the project or file instead). Run no command and use no tool: High Raven takes the lines from your reply.

To link a pull request instead: when the user asks to link a pull or merge request to this session because High Raven does not show it (it sees only those that gh, glab, git push or a GitHub or GitLab tool printed), run this command once in place of the above, and reply with the line it printed. Put the full URL that the user gave in place of URL and keep the single quotes. Do not run it when that URL holds a quote or a space.

```
%COMMAND% link --pr 'URL'
```
%POWERSHELL%)");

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

QString skillText(const SkillSetup &setup, QString *error)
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
    QString text = kText;
    text.replace("%NAME%"_L1, kSummarySkill);
    text.replace("%MARK%"_L1, kMark);
    text.replace("%COMMAND%"_L1, *command);
    // PowerShell takes a quoted path for a text unless it is told to run it.
    text.replace("%POWERSHELL%"_L1, command->startsWith(u'\'')
                                        ? u"\nIn PowerShell, put `& ` before the command.\n"_s
                                        : QString());
    return text;
}

QString skillFile(const QString &configFolder)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(configFolder)) + u"/skills/"_s +
           kSummarySkill + u"/SKILL.md"_s;
}

bool writeSkill(const QString &configFolder, const SkillSetup &setup, bool force, QString *error)
{
    const QString text = skillText(setup, error);
    if (text.isEmpty())
        return false;
    const QString path = skillFile(configFolder);
    QFile old(path);
    if (old.open(QIODevice::ReadOnly) && !force && !isOurs(QString::fromUtf8(old.readAll()))) {
        if (error)
            *error = u"%1 was written by someone else; --force replaces it"_s.arg(
                QDir::toNativeSeparators(path));
        return false;
    }
    old.close();
    QSaveFile file(path);
    if (!QDir().mkpath(QFileInfo(path).path()) || !file.open(QIODevice::WriteOnly) ||
        file.write(text.toUtf8()) < 0 || !file.commit()) {
        if (error)
            *error = u"%1: %2"_s.arg(QDir::toNativeSeparators(path), file.errorString());
        return false;
    }
    return true;
}

bool readSkill(const QString &configFolder, QString *text)
{
    QFile file(skillFile(configFolder));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    *text = QString::fromUtf8(file.readAll());
    return isOurs(*text);
}

bool removeSkill(const QString &configFolder, QString *error)
{
    const QString path = skillFile(configFolder);
    if (QString text; !readSkill(configFolder, &text))
        return true;
    QFile file(path);
    if (!file.remove()) {
        if (error)
            *error = u"%1: %2"_s.arg(QDir::toNativeSeparators(path), file.errorString());
        return false;
    }
    QDir().rmdir(QFileInfo(path).path()); // only when nothing else is in it
    return true;
}

} // namespace highraven
