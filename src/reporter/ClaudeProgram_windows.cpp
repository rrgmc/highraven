#include "reporter/ClaudeProgram.h"

#include "platform/core/SystemFolders.h"

#include <QDir>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

bool holdsAnyOf(const QString &text, QStringView characters)
{
    return std::any_of(text.begin(), text.end(),
                       [characters](QChar c) { return characters.contains(c); });
}

// Quoted as the C runtime reads it, which is what the program behind the .cmd does. Always in
// quotes, so that an empty argument stays one.
QString quoted(const QString &argument)
{
    QString result = u"\""_s;
    qsizetype slashes = 0;
    for (const QChar c : argument) {
        if (c == u'\\') {
            ++slashes;
            continue;
        }
        result += QString(c == u'"' ? 2 * slashes + 1 : slashes, u'\\') + c;
        slashes = 0;
    }
    return result + QString(2 * slashes, u'\\') + u'"';
}

// cmd.exe reads the line twice: for its own /c, and again where the .cmd passes on %*. Three
// carets leave one for the second time.
QString escapedTwice(const QString &text)
{
    constexpr QStringView kSpecial = u"()[]%!^\"`<>&|;, \t*?=";
    QString result;
    for (const QChar c : text) {
        if (kSpecial.contains(c))
            result += u"^^^"_s;
        result += c;
    }
    return result;
}

} // namespace

QStringList claudeNames()
{
    return {u"claude.exe"_s, u"claude.cmd"_s};
}

QStringList claudePlaces(const QProcessEnvironment &environment)
{
    QStringList places{homeFolder() + u"/.local/bin/claude.exe"_s};
    if (const QString data = environment.value(u"APPDATA"_s); !data.isEmpty())
        places.append(QDir::fromNativeSeparators(data) + u"/npm/claude.cmd"_s);
    return places;
}

std::optional<ChildCommand> programCommand(const QString &program, const QStringList &arguments,
                                           const QProcessEnvironment &environment, QString *error)
{
    ChildCommand command;
    command.program = program;
    if (!program.endsWith(".cmd"_L1, Qt::CaseInsensitive) &&
        !program.endsWith(".bat"_L1, Qt::CaseInsensitive)) {
        command.arguments = arguments;
        return command;
    }
    // These cannot be escaped: % is replaced before a caret counts, and a line break ends it all.
    constexpr QStringView kNever = u"%!\r\n";
    const QString script = QDir::toNativeSeparators(program);
    if (holdsAnyOf(script, kNever) || script.contains(u'"')) {
        if (error)
            *error = script + u" cannot be run through cmd.exe: name claude.exe in the config"_s;
        return std::nullopt;
    }
    command.program = environment.value(u"ComSpec"_s, u"cmd.exe"_s);
    command.rawArguments = u"/d /v:off /s /c \"\""_s + script + u'"';
    for (const QString &argument : arguments) {
        if (holdsAnyOf(argument, kNever)) {
            if (error)
                *error = u"cmd.exe cannot pass an argument: "_s + argument;
            return std::nullopt;
        }
        command.rawArguments += u' ' + escapedTwice(quoted(argument));
    }
    command.rawArguments += u'"';
    return command;
}

} // namespace highraven
