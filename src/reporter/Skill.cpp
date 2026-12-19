#include "reporter/Skill.h"

#include "reporter/ClaudeAdapter.h"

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
const QString kMark = QStringLiteral("Written by highraven-reporter skill");

const QString kText = QStringLiteral(R"(---
name: %NAME%
description: Sends a one- or two-line status of this session to the High Raven dashboard. Use only when the user runs /%NAME%, or asks to send this session's status to High Raven, or to link a pull request to this session there.
---
<!-- %MARK%. Running that again replaces this file, and edits here are lost then. -->
<!-- The command lines work in Git Bash and in PowerShell, the shells that Claude Code uses on Windows: forward slashes, and single quotes, which both take literally. -->

# Send this session's status to High Raven

1. Write one or two short lines about this session: what is being worked on, where it stands, and what it is waiting for, if anything. Plain text only: no secrets, no file contents, no local folder paths (name the project or file instead), no quotes, apostrophes or backticks.
2. Run this command once, with those lines in place of TEXT (keep the single quotes):

   ```
   %COMMAND% summary%ACCOUNT% --text 'TEXT'
   ```
%POWERSHELL%
3. Run nothing else. End with a reply that is exactly those lines and nothing else, whether or not the command worked: if it could not send them, they are taken from that reply.

To link a pull request instead: when the user asks to link a pull or merge request to this session because High Raven does not show it (it sees only those that gh, glab, git push or a GitHub or GitLab tool printed), skip the steps above, run `%COMMAND% link%ACCOUNT% --pr 'URL'` once with its full URL, and reply with the line it printed.
)");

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
    const auto account = setup.account.isEmpty()
                             ? std::optional<QString>(QString())
                             : sharedCommandLine({u"--account"_s, setup.account});
    if (!command || !account) {
        if (error)
            *error = u"a path or an account with a quote in it cannot be written for both shells"_s;
        return {};
    }
    QString text = kText;
    text.replace("%NAME%"_L1, kSummarySkill);
    text.replace("%MARK%"_L1, kMark);
    text.replace("%COMMAND%"_L1, *command);
    text.replace("%ACCOUNT%"_L1, account->isEmpty() ? QString() : u' ' + *account);
    // PowerShell takes a quoted path for a text unless it is told to run it.
    text.replace("%POWERSHELL%"_L1, command->startsWith(u'\'')
                                        ? u"\n   In PowerShell, put `& ` before the command.\n"_s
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
    if (old.open(QIODevice::ReadOnly) && !force && !old.readAll().contains(kMark.toUtf8())) {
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
    return text->contains(kMark);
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
