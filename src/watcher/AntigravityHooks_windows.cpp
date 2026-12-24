#include "watcher/AntigravityHooks.h"

#include <QRegularExpression>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QString quoted(const QString &word)
{
    static const QRegularExpression plain(
        QRegularExpression::anchoredPattern(u"[A-Za-z0-9_./:\\\\-]+"_s));
    if (plain.match(word).hasMatch())
        return word;
    // A backslash before the closing quote would make it a part of the word.
    qsizetype slashes = 0;
    while (slashes < word.size() && word[word.size() - 1 - slashes] == u'\\')
        ++slashes;
    return u'"' + word + QString(slashes, u'\\') + u'"';
}

} // namespace

// Antigravity passes it to cmd.exe as it is, where quotes hold a word together.
std::optional<QString> antigravityCommand(const QStringList &words, QString *error)
{
    QStringList written;
    for (const QString &word : words) {
        // cmd.exe puts the value of a variable in the place of %name%, in quotes too.
        if (word.contains(u'"') || word.contains(u'%') || word.contains(u'\n') ||
            word.contains(u'\r')) {
            if (error)
                *error =
                    u"cmd.exe cannot pass on a double quote, a percent sign or a line break: "_s +
                    word;
            return std::nullopt;
        }
        written.append(quoted(word));
    }
    return written.join(u' ');
}

QStringList antigravityWords(const QString &command)
{
    QStringList words;
    for (qsizetype i = 0; i < command.size();) {
        QString word;
        if (command[i] == u'"') {
            const qsizetype end = command.indexOf(u'"', i + 1);
            if (end < 0)
                return {};
            word = command.sliced(i + 1, end - i - 1);
            qsizetype slashes = 0;
            while (slashes < word.size() && word[word.size() - 1 - slashes] == u'\\')
                ++slashes;
            word.chop(slashes / 2);
            i = end + 1;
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

QStringList antigravityNames()
{
    return {u"agy.exe"_s, u"agy.cmd"_s};
}

QStringList antigravityPlaces(const QProcessEnvironment &)
{
    return {}; // only the PATH: where its installer puts it was not seen
}

} // namespace highraven
