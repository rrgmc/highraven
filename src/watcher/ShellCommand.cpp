#include "watcher/ShellCommand.h"

#include <QDir>
#include <QRegularExpression>

namespace highraven
{

using namespace Qt::StringLiterals;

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

ShellVariables::ShellVariables() : m_values{{u"HOME"_s, QDir::homePath()}} {}

void ShellVariables::read(const QStringList &words)
{
    static const QStringList declaring{u"export"_s, u"local"_s, u"declare"_s, u"readonly"_s,
                                       u"typeset"_s};
    static const QStringList opening{u"if"_s,    u"for"_s,  u"while"_s,
                                     u"until"_s, u"case"_s, u"select"_s};
    static const QStringList closing{u"fi"_s, u"done"_s, u"esac"_s};
    static const QStringList inside{u"then"_s, u"else"_s, u"do"_s};
    static const QRegularExpression assignment(u"^([A-Za-z_][A-Za-z0-9_]*)(\\+?)=(.*)$"_s,
                                               QRegularExpression::DotMatchesEverythingOption);
    if (words.isEmpty())
        return;
    if (opening.contains(words.first())) {
        ++m_blocks;
        m_values.remove(words.value(1)); // for R in …
        return;
    }
    if (closing.contains(words.first())) {
        m_blocks = qMax(0, m_blocks - 1);
        return;
    }
    // Whether a branch is taken, or how often a loop runs, is not known.
    const bool isUncertain = m_blocks > 0;
    qsizetype first = inside.contains(words.first()) ? 1 : 0;
    const bool declares = declaring.contains(words.value(first));
    if (declares)
        ++first;
    QHash<QString, QString> values;
    for (qsizetype i = first; i < words.size(); ++i) {
        const auto match = assignment.match(words[i]);
        if (!match.hasMatch()) {
            if (declares)
                continue; // an option, or a name without a value
            return;       // R=/code git push: only that command has it
        }
        const QString name = match.captured(1);
        const QString value = expanded(match.captured(3));
        if (isUncertain || !match.captured(2).isEmpty() || value.contains(u'$') ||
            value.contains(u'`')) {
            m_values.remove(name);
            values.remove(name);
            // The rest can be the words of a command whose output it takes: R=$(mktemp -d).
            if (value.contains("$("_L1) || value.contains(u'`'))
                break;
        } else {
            values.insert(name, value);
        }
    }
    m_values.insert(values);
}

QString ShellVariables::expanded(const QString &word) const
{
    static const QRegularExpression variable(
        u"\\$(?:([A-Za-z_][A-Za-z0-9_]*)|\\{([A-Za-z_][A-Za-z0-9_]*)\\})"_s);
    QString result;
    qsizetype end = 0;
    for (auto it = variable.globalMatch(word); it.hasNext();) {
        const auto match = it.next();
        const auto value = m_values.constFind(match.captured(1) + match.captured(2));
        result += QStringView(word).sliced(end, match.capturedStart() - end);
        result += value == m_values.cend() ? match.captured() : *value;
        end = match.capturedEnd();
    }
    return result + QStringView(word).sliced(end);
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
