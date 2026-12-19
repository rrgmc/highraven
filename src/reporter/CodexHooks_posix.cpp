#include "reporter/CodexHooks.h"

#include "platform/core/SystemFolders.h"

#include <QRegularExpression>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// A single quote ends the text, stands alone behind a backslash, and begins the text again.
const QString kQuote = QStringLiteral("'\\''");

QString quoted(const QString &word)
{
    static const QRegularExpression plain(
        QRegularExpression::anchoredPattern(u"[A-Za-z0-9_./:-]+"_s));
    if (plain.match(word).hasMatch())
        return word;
    return u'\'' + QString(word).replace(u'\'', kQuote) + u'\'';
}

} // namespace

std::optional<QString> codexCommand(const QStringList &words, QString *)
{
    QStringList written;
    for (const QString &word : words)
        written.append(quoted(word));
    return written.join(u' ');
}

QStringList codexWords(const QString &command)
{
    QStringList words;
    for (qsizetype i = 0; i < command.size();) {
        QString word;
        if (command[i] == u'\'') {
            while (true) {
                const qsizetype end = command.indexOf(u'\'', i + 1);
                if (end < 0)
                    return {};
                word += command.sliced(i + 1, end - i - 1);
                i = end;
                if (command.sliced(i, std::min<qsizetype>(kQuote.size(), command.size() - i)) !=
                    kQuote)
                    break;
                word += u'\'';
                i += kQuote.size() - 1; // at the quote that begins it again
            }
            ++i;
        } else {
            while (i < command.size() && command[i] != u' ')
                word += command[i++];
            if (quoted(word) != word)
                return {}; // more than a word to the shell
        }
        words.append(word);
        if (i < command.size() && command[i++] != u' ')
            return {};
    }
    return words;
}

QStringList codexNames()
{
    return {u"codex"_s};
}

QStringList codexPlaces(const QProcessEnvironment &)
{
    const QString home = homeFolder();
    return {home + u"/.local/bin/codex"_s, u"/opt/homebrew/bin/codex"_s, u"/usr/local/bin/codex"_s};
}

} // namespace highraven
