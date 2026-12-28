#include "watcher/ApprovalText.h"

#include "watcher/Text.h"
#include "watcher/ToolCall.h"

#include <QRegularExpression>
#include <QStringList>
#include <QUuid>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMostRead = 64 * 1024; // of a command line, in characters
constexpr int kMostNested = 50;            // quotes and substitutions within each other
constexpr qsizetype kMostNames = 3;
constexpr qsizetype kMostFileName = 60;

struct Word {
    QString text;
    bool isPlain = true; // nothing of it was in quotes, or is what another command prints
};

// Cuts a command line of Bash or PowerShell into its simple commands. splitCommand() is for finding
// what is known, and takes the lines of a here-document or a comment for commands. Here each word
// may be shown, so what is not surely a command is left out, and isWhole() says so.
class CommandLine
{
public:
    explicit CommandLine(const QString &text) : m_text(QStringView(text).left(kMostRead))
    {
        read();
        if (text.size() > kMostRead) {
            m_isWhole = false;
            if (!m_commands.isEmpty()) // it can be cut in the middle of its name
                m_commands.removeLast();
        }
    }

    const QList<QList<Word>> &commands() const { return m_commands; }
    bool isWhole() const { return m_isWhole; }

private:
    bool atEnd() const { return m_at >= m_text.size(); }
    QChar at(qsizetype place) const
    {
        return place >= 0 && place < m_text.size() ? m_text[place] : QChar();
    }

    void add(QChar c)
    {
        m_word.text += c;
        m_inWord = true;
    }

    void addHidden()
    {
        m_word.isPlain = false;
        m_inWord = true;
    }

    void endWord()
    {
        if (m_inWord)
            m_commands.last().append(m_word);
        m_word = {};
        m_inWord = false;
    }

    void endCommand()
    {
        endWord();
        if (!m_commands.last().isEmpty())
            m_commands.emplaceBack();
    }

    void read()
    {
        while (!atEnd()) {
            const QChar c = at(m_at);
            const QChar next = at(m_at + 1);
            if (c == u'\\') {
                if (next == u'\n' || next == u'\r') {
                    m_at += next == u'\r' && at(m_at + 2) == u'\n' ? 3 : 2;
                } else if (u";&|<>'\"`$()# \t"_s.contains(next) && !next.isNull()) {
                    addHidden();
                    m_at += 2;
                } else { // a path of Windows
                    add(c);
                    ++m_at;
                }
            } else if (c == u'@' && !m_inWord && (next == u'\'' || next == u'"') &&
                       (at(m_at + 2) == u'\n' || at(m_at + 2) == u'\r')) {
                addHidden(); // a here-string of PowerShell
                skipPast(u'\n' + QString(next) + u'@');
            } else if (skipHidden()) {
                addHidden();
            } else if (c == u'#' && !m_inWord) {
                skipLine();
            } else if (c == u' ' || c == u'\t') {
                endWord();
                ++m_at;
            } else if (c == u'\n' || c == u'\r') {
                endCommand();
                skipLineEnd();
            } else if (c == u';' || c == u'|' ||
                       (c == u'&' && next != u'>' && at(m_at - 1) != u'>' &&
                        at(m_at - 1) != u'<')) { // not 2>&1 or &>file
                endCommand();
                ++m_at;
            } else {
                add(c);
                ++m_at;
            }
        }
        endWord();
        if (!m_hereDocuments.isEmpty())
            m_isWhole = false;
        if (m_commands.last().isEmpty())
            m_commands.removeLast();
    }

    // Goes past quotes, the output of another command and the mark of a here-document, if one of
    // them is here.
    bool skipHidden()
    {
        const QChar c = at(m_at);
        const QChar next = at(m_at + 1);
        if (c == u'\'') {
            const bool escapes = at(m_at - 1) == u'$';
            for (++m_at; !atEnd() && at(m_at) != u'\''; ++m_at) {
                if (escapes && at(m_at) == u'\\')
                    ++m_at;
            }
            end();
        } else if (c == u'"') {
            skipQuotes();
        } else if (c == u'`') {
            m_isWhole = false;
            const qsizetype close = m_text.indexOf(u'`', m_at + 1);
            m_at = close < 0 ? m_at + 1 : close + 1; // PowerShell has single ones
        } else if (next == u'(' && (c == u'$' || c == u'<' || c == u'>')) {
            skipSubstitution();
        } else if (c == u'<' && next == u'<' && at(m_at + 2) == u'<') {
            m_at += 3;
        } else if (c == u'<' && next == u'<') {
            noteHereDocument();
        } else {
            return false;
        }
        return true;
    }

    // Past the character that closes something, or the text ended within it.
    void end()
    {
        if (atEnd())
            m_isWhole = false;
        ++m_at;
    }

    bool goesDeeper()
    {
        if (++m_depth <= kMostNested)
            return true;
        m_isWhole = false;
        m_at = m_text.size();
        --m_depth;
        return false;
    }

    void skipQuotes()
    {
        if (!goesDeeper())
            return;
        ++m_at;
        while (!atEnd() && at(m_at) != u'"') {
            if (at(m_at) == u'$' && at(m_at + 1) == u'(') {
                skipSubstitution();
                continue;
            }
            if (at(m_at) == u'`')
                m_isWhole = false;
            m_at += at(m_at) == u'\\' ? 2 : 1;
        }
        end();
        --m_depth;
    }

    void skipSubstitution()
    {
        m_isWhole = false;
        if (!goesDeeper())
            return;
        m_at += 2;
        for (int open = 1; !atEnd();) {
            const QChar c = at(m_at);
            if (skipHidden())
                continue;
            if (c == u'#' && at(m_at - 1).isSpace()) {
                skipLine();
                continue;
            }
            if (c == u'\n' || c == u'\r') {
                skipLineEnd();
                continue;
            }
            m_at += c == u'\\' ? 2 : 1;
            if (c == u'(')
                ++open;
            if (c == u')' && --open == 0)
                break;
        }
        --m_depth;
    }

    void skipLine()
    {
        while (!atEnd() && at(m_at) != u'\n' && at(m_at) != u'\r')
            ++m_at;
    }

    void skipPast(const QString &mark)
    {
        const qsizetype found = m_text.indexOf(mark, m_at);
        m_isWhole = m_isWhole && found >= 0;
        m_at = found < 0 ? m_text.size() : found + mark.size();
    }

    // "<<EOF", "<<-EOF", "<< 'EOF'": the text begins on the next line.
    void noteHereDocument()
    {
        m_at += at(m_at + 2) == u'-' ? 3 : 2;
        while (at(m_at) == u' ' || at(m_at) == u'\t')
            ++m_at;
        QString mark;
        for (; !atEnd() && !u" \t\r\n;&|<>()"_s.contains(at(m_at)); ++m_at) {
            if (!u"'\"\\"_s.contains(at(m_at)))
                mark += at(m_at);
        }
        m_hereDocuments.append(mark);
    }

    // Past the line's end, and the texts that a here-document began in that line.
    void skipLineEnd()
    {
        m_at += at(m_at) == u'\r' && at(m_at + 1) == u'\n' ? 2 : 1;
        while (!m_hereDocuments.isEmpty() && !atEnd()) {
            const qsizetype start = m_at;
            skipLine();
            if (m_text.sliced(start, m_at - start).trimmed() == m_hereDocuments.first()) {
                m_hereDocuments.removeFirst();
                if (m_hereDocuments.isEmpty())
                    return;
            }
            if (!atEnd())
                ++m_at;
        }
    }

    QStringView m_text;
    qsizetype m_at = 0;
    int m_depth = 0;
    bool m_isWhole = true;
    QList<QList<Word>> m_commands = QList<QList<Word>>(1);
    Word m_word;
    bool m_inWord = false;
    QStringList m_hereDocuments; // the marks that end those of this line
};

// The next word after `at` that is no option.
QString nextArgument(const QList<Word> &words, qsizetype &at)
{
    // With a value of their own, for the programs of whatItDoes().
    static const QStringList withValue{u"-C"_s,          u"-c"_s,        u"-R"_s,
                                       u"--repo"_s,      u"-n"_s,        u"-f"_s,
                                       u"--namespace"_s, u"--context"_s, u"--file"_s};
    static const QRegularExpression name(u"\\A[a-z][a-z0-9:_-]{0,24}\\)*\\z"_s);
    while (++at < words.size()) {
        const Word &word = words[at];
        if (word.isPlain && word.text.startsWith(u'-')) {
            if (withValue.contains(word.text))
                ++at;
            continue;
        }
        if (!word.isPlain || !name.match(word.text).hasMatch())
            return {};
        return QString(word.text).remove(u')');
    }
    return {};
}

// " push" of "git push". Only of programs whose first word is known to be a command of theirs: of
// any other it could be a password as well.
QString whatItDoes(const QString &program, const QList<Word> &words, qsizetype at)
{
    static const QStringList known{
        u"apt"_s,    u"apt-get"_s, u"aws"_s,       u"brew"_s,    u"bun"_s,       u"bundle"_s,
        u"cargo"_s,  u"choco"_s,   u"composer"_s,  u"conda"_s,   u"dnf"_s,       u"docker"_s,
        u"dotnet"_s, u"flutter"_s, u"gem"_s,       u"gh"_s,      u"git"_s,       u"glab"_s,
        u"go"_s,     u"helm"_s,    u"just"_s,      u"kubectl"_s, u"launchctl"_s, u"make"_s,
        u"npm"_s,    u"npx"_s,     u"pip"_s,       u"pip3"_s,    u"pnpm"_s,      u"podman"_s,
        u"poetry"_s, u"rustup"_s,  u"scoop"_s,     u"swift"_s,   u"systemctl"_s, u"task"_s,
        u"uv"_s,     u"uvx"_s,     u"terraform"_s, u"winget"_s,  u"xcrun"_s,     u"yarn"_s};
    static const QStringList inTwoWords{u"aws"_s, u"gh"_s, u"glab"_s};
    if (!known.contains(program))
        return {};
    const QString first = nextArgument(words, at);
    if (first.isEmpty())
        return {};
    const bool goesOn = inTwoWords.contains(program) || first == "compose"_L1 ||
                        (first == "run"_L1 && program != "docker"_L1 && program != "podman"_L1);
    const QString second = goesOn ? nextArgument(words, at) : QString();
    return u' ' + first + (second.isEmpty() ? QString() : u' ' + second);
}

struct Names {
    QStringList names;
    bool isAll = true; // nothing else would run
    bool changesFolder = false;
    bool isInCase = false; // where a command can follow its pattern: "a) make"
};

void addName(const QList<Word> &words, Names &found)
{
    static const QRegularExpression assignment(u"\\A(?:\\$env:)?[A-Za-z_][A-Za-z0-9_]*\\+?="_s,
                                               QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression variable(u"\\A\\$[A-Za-z_:][A-Za-z0-9_:]*\\z"_s);
    static const QRegularExpression name(u"\\A(?=.*[A-Za-z0-9])[A-Za-z0-9_.+-]{1,40}\\z"_s);
    static const QStringList before{u"if"_s,    u"then"_s,  u"else"_s,    u"elif"_s,    u"do"_s,
                                    u"while"_s, u"until"_s, u"!"_s,       u"time"_s,    u"env"_s,
                                    u"nohup"_s, u"exec"_s,  u"command"_s, u"builtin"_s, u"call"_s};
    static const QStringList silent{u"for"_s,  u"select"_s, u"fi"_s, u"done"_s,
                                    u"esac"_s, u"["_s,      u"[["_s};
    static const QStringList folder{u"cd"_s, u"chdir"_s, u"pushd"_s, u"popd"_s, u"set-location"_s};
    static const QStringList sudoValues{u"-u"_s, u"-g"_s, u"-h"_s, u"-p"_s, u"-C"_s,
                                        u"-D"_s, u"-U"_s, u"-R"_s, u"-T"_s};
    QString as; // "sudo "
    for (qsizetype i = 0; i < words.size(); ++i) {
        QString word = words[i].text;
        if (assignment.match(word).hasMatch())
            continue;
        if (variable.match(word).hasMatch() && i + 1 < words.size() &&
            words[i + 1].text == "="_L1) {
            ++i;
            continue;
        }
        if (found.isInCase && words[i].isPlain && word.endsWith(u')') && i + 1 < words.size())
            continue;
        while (word.startsWith(u'(') || word.startsWith(u'{'))
            word.removeFirst();
        while (word.endsWith(u')') || word.endsWith(u'}'))
            word.chop(1);
        if (words[i].isPlain && word.isEmpty())
            continue;
        if (!words[i].isPlain) {
            found.isAll = false;
            return;
        }
        if (before.contains(word)) {
            if (i + 1 < words.size() && words[i + 1].text.startsWith(u'-')) {
                found.isAll = false;
                return;
            }
            continue;
        }
        if (word == "sudo"_L1 || word == "doas"_L1) {
            as = word + u' ';
            while (i + 1 < words.size() && words[i + 1].text.startsWith(u'-'))
                i += sudoValues.contains(words[i + 1].text) ? 2 : 1;
            continue;
        }
        if (silent.contains(word)) {
            found.isInCase = found.isInCase && word != "esac"_L1;
            return;
        }
        if (folder.contains(word.toLower())) {
            found.changesFolder = true;
            return;
        }
        word = word.sliced(std::max(word.lastIndexOf(u'/'), word.lastIndexOf(u'\\')) + 1);
        for (const QLatin1StringView ending : {".exe"_L1, ".cmd"_L1, ".bat"_L1, ".com"_L1}) {
            if (word.endsWith(ending, Qt::CaseInsensitive))
                word.chop(ending.size());
        }
        // The first pattern and its command are in the same line.
        found.isInCase = found.isInCase || word == "case"_L1;
        if (word == "case"_L1 || word == "function"_L1 || !name.match(word).hasMatch()) {
            found.isAll = false;
            return;
        }
        const QString all = as + word + whatItDoes(word.toLower(), words, i);
        if (found.names.contains(all))
            return;
        if (found.names.size() == kMostNames)
            found.isAll = false;
        else
            found.names.append(all);
        return;
    }
    if (!as.isEmpty())
        found.isAll = false;
}

QString runText(const QString &command)
{
    const CommandLine line(command);
    Names found;
    found.isAll = line.isWhole();
    for (const QList<Word> &words : line.commands())
        addName(words, found);
    if (found.names.isEmpty())
        return found.isAll && found.changesFolder ? u"Run cd?"_s : u"Run a command?"_s;
    if (!found.isAll)
        found.names.append(u"…"_s);
    return u"Run %1?"_s.arg(found.names.join(", "_L1));
}

QString fileName(const QString &path)
{
    QStringView name = path;
    while (name.endsWith(u'/') || name.endsWith(u'\\'))
        name.chop(1);
    return shortened(
        name.sliced(std::max(name.lastIndexOf(u'/'), name.lastIndexOf(u'\\')) + 1).toString(),
        kMostFileName);
}

QString filesText(const QStringList &paths)
{
    const QString first = fileName(paths.first());
    return paths.size() > 1 ? u"%1 and %2 more"_s.arg(first).arg(paths.size() - 1) : first;
}

// "Use send_message of gmail?" for mcp__gmail__send_message. Some servers have only an ID.
QString serverToolText(const QString &tool)
{
    const QString server = tool.section("__"_L1, 1, 1);
    const QString name = tool.section("__"_L1, 2);
    if (name.isEmpty())
        return u"Use %1?"_s.arg(tool);
    return server.isEmpty() || !QUuid::fromString(server).isNull()
               ? u"Use %1?"_s.arg(name)
               : u"Use %1 of %2?"_s.arg(name, server);
}

QString textOf(const ToolCall &call)
{
    if (call.tool.isEmpty())
        return {};
    if (!call.command.isEmpty())
        return runText(call.command);
    if (call.tool.startsWith("mcp__"_L1)) // its paths can be of anything, such as to delete
        return serverToolText(call.tool);
    if (!call.site.isEmpty())
        return u"Open %1?"_s.arg(call.site);
    if (call.paths.isEmpty() || fileName(call.paths.first()).isEmpty())
        return u"Use %1?"_s.arg(call.tool);
    // To move to a worktree is work too.
    if (call.isWork && call.tool != "EnterWorktree"_L1)
        return u"Edit %1?"_s.arg(filesText(call.paths));
    return u"Use %1 on %2?"_s.arg(call.tool, filesText(call.paths));
}

} // namespace

QString approvalText(const ToolCall &call)
{
    return lineToSend(textOf(call));
}

} // namespace highraven
