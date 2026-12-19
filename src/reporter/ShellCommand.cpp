#include "reporter/ShellCommand.h"

namespace highraven
{

QList<QStringList> splitCommand(const QString &command)
{
    QList<QStringList> commands(1);
    QString word;
    bool inWord = false; // also for an empty word in quotes
    QChar quote;
    const auto endWord = [&] {
        if (inWord)
            commands.last().append(word);
        word.clear();
        inWord = false;
    };
    for (const QChar c : command) {
        if (!quote.isNull()) {
            if (c == quote)
                quote = {};
            else
                word += c;
        } else if (c == u'\'' || c == u'"') {
            quote = c;
            inWord = true;
        } else if (c == u' ' || c == u'\t') {
            endWord();
        } else if (c == u';' || c == u'&' || c == u'|' || c == u'\n' || c == u'\r') {
            endWord();
            if (!commands.last().isEmpty())
                commands.emplaceBack();
        } else {
            word += c;
            inWord = true;
        }
    }
    endWord();
    if (commands.last().isEmpty())
        commands.removeLast();
    return commands;
}

QString commandName(const QString &word)
{
    qsizetype start = 0;
    while (start < word.size() && (word[start] == u'(' || word[start] == u'{'))
        ++start;
    QString name = word.sliced(start).toLower();
    if (name.endsWith(QLatin1StringView(".exe")))
        name.chop(4);
    return name;
}

} // namespace highraven
