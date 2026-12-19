#include "reporter/ClaudeProgram.h"

#include "reporter/SessionCache.h"
#include "reporter/Text.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// One line each and without % or !, so that they pass through cmd.exe.
const QString kSystemPrompt = QStringLiteral(
    "You write the status line of a Claude Code session for a dashboard. Reply with one line of "
    "plain text, at most 300 characters: what is being worked on and where it stands, or what it "
    "is waiting for. No preamble, no markdown, no quotes. Never include secrets, credentials, "
    "keys, file contents or local folder paths: name the project or file instead.");
const QString kInstruction = QStringLiteral(
    "Write the one-line status of the Claude Code session whose recent prompts and last reply are "
    "given as input.");

} // namespace

QString findClaude(const QString &configured, const QProcessEnvironment &environment,
                   QString *error)
{
    if (!configured.isEmpty()) {
        const QString found = QStandardPaths::findExecutable(configured);
        if (found.isEmpty() && error)
            *error = u"%1, the \"claude\" of the config, is no program"_s.arg(
                QDir::toNativeSeparators(configured));
        return found;
    }
    QStringList folders;
    const QStringList path =
        environment.value(u"PATH"_s).split(QDir::listSeparator(), Qt::SkipEmptyParts);
    for (const QString &folder : path) {
        // Never from wherever this happens to run.
        if (QDir::isAbsolutePath(folder))
            folders.append(folder);
    }
    if (!folders.isEmpty()) {
        const QStringList names = claudeNames();
        for (const QString &name : names) {
            if (const QString found = QStandardPaths::findExecutable(name, folders);
                !found.isEmpty())
                return found;
        }
    }
    const QStringList places = claudePlaces(environment);
    for (const QString &place : places) {
        if (const QFileInfo file(place); file.isFile() && file.isExecutable())
            return place;
    }
    if (error)
        *error = QStringLiteral("claude was not found; name it as \"claude\" in the \"summaries\" "
                                "of Reporter's config.json");
    return {};
}

std::optional<ChildCommand> summaryCommand(const QString &program, const QString &model,
                                           const CachedSession &session,
                                           const QProcessEnvironment &environment, QString *error)
{
    const QStringList arguments{u"-p"_s,
                                u"--model"_s,
                                model,
                                u"--settings"_s,
                                u"{\"disableAllHooks\": true}"_s,
                                u"--setting-sources"_s,
                                QString(),
                                u"--system-prompt"_s,
                                kSystemPrompt,
                                u"--strict-mcp-config"_s,
                                u"--disable-slash-commands"_s,
                                u"--tools"_s,
                                QString(),
                                u"--no-session-persistence"_s,
                                kInstruction};
    auto command = programCommand(program, arguments, environment, error);
    if (!command)
        return std::nullopt;
    QProcessEnvironment variables = environment;
    variables.insert(u"HIGHRAVEN_SUMMARY"_s, u"1"_s); // our own hook does nothing then
    // The session's account pays for its summary.
    if (session.configFolder.isEmpty())
        variables.remove(u"CLAUDE_CONFIG_DIR"_s);
    else
        variables.insert(u"CLAUDE_CONFIG_DIR"_s, session.configFolder);
    // What a service manager gives as the PATH may lack the program beside it that runs it (node).
    const QString folder = QDir::toNativeSeparators(QFileInfo(program).absolutePath());
    variables.insert(u"PATH"_s, folder + QDir::listSeparator() + variables.value(u"PATH"_s));
    command->environment = variables;
    command->input = summaryInput(session);
    command->outputLimit = 64 * 1024;
    return command;
}

QByteArray summaryInput(const CachedSession &session)
{
    QString text;
    if (!session.prompts.isEmpty()) {
        text = u"Recent prompts from the user, oldest first:\n"_s;
        int number = 0;
        for (const QString &prompt : session.prompts) {
            ++number;
            text += u"\n[prompt "_s + QString::number(number) + u"]\n"_s + prompt + u'\n';
        }
    }
    if (!session.reply.isEmpty()) {
        if (!text.isEmpty())
            text += u'\n';
        text += u"The assistant's last reply:\n\n"_s + session.reply + u'\n';
    }
    return text.toUtf8();
}

QString summaryIn(const QByteArray &output)
{
    const QStringList lines = QString::fromUtf8(output).split(u'\n');
    for (const QString &line : lines) {
        if (const QString summary = cleanLine(withoutLocalPaths(line)); !summary.isEmpty())
            return summary;
    }
    return {};
}

} // namespace highraven
