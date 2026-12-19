#include "reporter/CodexHooks.h"

#include "platform/core/SystemFolders.h"

#include <QDir>
#include <QRegularExpression>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// PowerShell takes the curly ones for the same thing.
bool isQuote(QChar c)
{
    return c == u'\'' || (c >= QChar(0x2018) && c <= QChar(0x201B));
}

QString quoted(const QString &word)
{
    static const QRegularExpression plain(
        QRegularExpression::anchoredPattern(u"[A-Za-z0-9_./:\\\\-]+"_s));
    if (plain.match(word).hasMatch())
        return word;
    QString result = u"'"_s;
    for (const QChar c : word)
        result += isQuote(c) ? QString(2, c) : QString(c);
    return result + u'\'';
}

} // namespace

// Codex runs it as powershell.exe -Command. A program in quotes is a text there, which only & runs.
std::optional<QString> codexCommand(const QStringList &words, QString *error)
{
    QString command = u"&"_s;
    for (const QString &word : words) {
        // PowerShell does not pass a double quote on as it is.
        if (word.contains(u'"') || word.contains(u'\n') || word.contains(u'\r')) {
            if (error)
                *error = u"PowerShell cannot pass on a double quote or a line break: "_s + word;
            return std::nullopt;
        }
        command += u' ' + quoted(word);
    }
    return command;
}

QStringList codexWords(const QString &command)
{
    if (!command.startsWith("& "_L1))
        return {};
    QStringList words;
    for (qsizetype i = 1; i < command.size();) {
        if (command[i] != u' ')
            return {};
        ++i;
        QString word;
        if (i < command.size() && isQuote(command[i])) {
            for (++i;; ++i) {
                if (i >= command.size())
                    return {};
                if (isQuote(command[i]) && (++i >= command.size() || !isQuote(command[i])))
                    break;
                word += command[i];
            }
        } else {
            while (i < command.size() && command[i] != u' ')
                word += command[i++];
        }
        words.append(word);
    }
    return words;
}

QStringList codexNames()
{
    return {u"codex.exe"_s, u"codex.cmd"_s};
}

QStringList codexPlaces(const QProcessEnvironment &environment)
{
    QStringList places;
    if (const QString data = environment.value(u"LOCALAPPDATA"_s); !data.isEmpty())
        places.append(QDir::fromNativeSeparators(data) + u"/Programs/OpenAI/Codex/bin/codex.exe"_s);
    if (const QString data = environment.value(u"APPDATA"_s); !data.isEmpty())
        places.append(QDir::fromNativeSeparators(data) + u"/npm/codex.cmd"_s);
    return places;
}

} // namespace highraven
