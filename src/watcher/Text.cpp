#include "watcher/Text.h"

#include "protocol/Event.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QStringTokenizer>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMaxTitleSource = 4096;
const QString kHidden = QStringLiteral("[secret]");

} // namespace

QString shortened(const QString &text, qsizetype length)
{
    const QString trimmed = text.trimmed();
    if (trimmed.size() <= length)
        return trimmed;
    // A character can take two places in a QString, and must not be cut in half.
    qsizetype place = 0;
    qsizetype cut = 0;
    for (qsizetype count = 0; place < trimmed.size(); ++count) {
        if (count == length - 1)
            cut = place;
        if (count == length)
            return trimmed.first(cut).trimmed() + u'…';
        const bool pair = trimmed[place].isHighSurrogate() && place + 1 < trimmed.size() &&
                          trimmed[place + 1].isLowSurrogate();
        place += pair ? 2 : 1;
    }
    return trimmed;
}

QStringList optionNames(const QJsonValue &options)
{
    QStringList names;
    const QJsonArray given = options.toArray();
    for (const QJsonValue &option : given)
        names.append(withoutLocalPaths(
            withoutSecrets(option.isString() ? option.toString() : option["label"_L1].toString())));
    return cleanOptions(names);
}

QString withoutLocalPaths(const QString &text, UnixPaths which)
{
    static const QStringList folders{u"home"_s, u"Users"_s,   u"root"_s,         u"tmp"_s,
                                     u"var"_s,  u"private"_s, u"opt"_s,          u"srv"_s,
                                     u"mnt"_s,  u"media"_s,   u"Volumes"_s,      u"usr"_s,
                                     u"etc"_s,  u"Library"_s, u"Applications"_s, u"run"_s};
    // After the start, a space, a quote or a bracket, so that "and/or" and URLs stay: a drive path,
    // a UNC path, or a Unix path of at least two parts.
    static const QRegularExpression path(
        QStringLiteral(R"((^|[\s(\[{"'`=,;]))"
                       R"(((?:[A-Za-z]:[\\/]|\\\\[^\s\\/]+[\\/])[^\s"'`<>|]*)"
                       R"(|/[^\s/"'`<>|]+/[^\s"'`<>|]*))"));
    // What ends a sentence and not a path.
    static const QString ending = QStringLiteral(".,;:!?)]}");

    QString result;
    qsizetype done = 0;
    for (const QRegularExpressionMatch &match : path.globalMatch(text)) {
        const QStringView whole = match.capturedView(2);
        if (which == UnixPaths::OfFiles && whole.startsWith(u'/') &&
            !folders.contains(whole.sliced(1, whole.indexOf(u'/', 1) - 1).toString()))
            continue;
        qsizetype end = whole.size();
        while (end > 0 && ending.contains(whole[end - 1]))
            --end;
        QStringView name = whole.first(end);
        while (name.endsWith(u'/') || name.endsWith(u'\\'))
            name.chop(1);
        name = name.sliced(std::max(name.lastIndexOf(u'/'), name.lastIndexOf(u'\\')) + 1);
        if (name.endsWith(u':')) // only a drive
            name = {};
        result += QStringView(text).sliced(done, match.capturedStart(2) - done);
        result += name;
        result += whole.sliced(end);
        done = match.capturedEnd(2);
    }
    return result + QStringView(text).sliced(done);
}

QString withoutSecrets(const QString &text)
{
    static const QRegularExpression secret(
        QStringLiteral(R"(-----BEGIN [A-Z ]*PRIVATE KEY-----[\s\S]*?(?:-----END [A-Z ]*-----|\z))"
                       R"(|(?<![A-Za-z0-9_-])(?:)"
                       R"(sk-[A-Za-z0-9_-]{20,})"
                       R"(|gh[opsur]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{30,})"
                       R"(|gl(?:pat|ptt|dt|rt|cbt)-[A-Za-z0-9_.-]{20,})"
                       R"(|xox[abeoprs]-[A-Za-z0-9-]{10,})"
                       R"(|A(?:KIA|SIA)[A-Z0-9]{16}(?![A-Z0-9]))"
                       R"(|AIza[A-Za-z0-9_-]{35})"
                       R"(|npm_[A-Za-z0-9]{36})"
                       R"(|[sr]k_(?:live|test)_[A-Za-z0-9]{16,})"
                       R"(|hf_[A-Za-z0-9]{30,})"
                       R"(|GOCSPX-[A-Za-z0-9_-]{20,})"
                       R"(|SG\.[A-Za-z0-9_-]{16,}\.[A-Za-z0-9_-]{16,})"
                       R"(|eyJ[A-Za-z0-9_-]{10,}\.eyJ[A-Za-z0-9_-]{10,}\.[A-Za-z0-9_-]*))"));
    // https://user:password@host keeps its host. Some have no user, as redis://:password@host.
    static const QRegularExpression password(
        QStringLiteral(R"((?<=://)[^\s/:@]{0,200}:[^\s/@]{1,200}(?=@))"));
    // API_KEY=..., --password=... and ?token=... keep the name. A value in quotes goes up to the
    // closing one, and another up to a space or a "&", but without the end of the sentence. Not a
    // variable, as in PASSWORD=$DB_PASSWORD, nor a call, as in token=read(file).
    static const QRegularExpression value(
        QStringLiteral(
            R"re(((?:password|passwd|secret|token|(?:api|access|account|private|secret))re"
            R"re([_-]?key)=)(?!["']?(?:\$\{?\w+\}?(?![^\s"'&;,)])|\$[({]))re"
            R"re(|["']?[A-Za-z_][\w.:>-]{0,100}[(\[{][^)\]}\n]{0,200}[)\]}]))re"
            R"re((?|(")(?:[^"\\\n]|\\.){8,}(?=")|(')(?:[^'\\\n]|\\.){8,}(?=')|(["']?))re"
            R"re((?:[^\s"'`&]{7,}[^\s"'`&;,.:!?<>(){}\[\]]|[^\s"'`&;,<>(){}\[\]$]{8,})))re"),
        QRegularExpression::CaseInsensitiveOption);
    // With a digit, as "bearer authentication-scheme" is no token.
    static const QRegularExpression bearer(
        QStringLiteral(R"(\b(bearer\s+)(?=[^\s\d]*\d)[A-Za-z0-9._~+/-]{16,}=*)"),
        QRegularExpression::CaseInsensitiveOption);
    QString result = text;
    result.replace(secret, kHidden);
    result.replace(password, kHidden);
    result.replace(value, u"\\1\\2"_s + kHidden);
    result.replace(bearer, u"\\1"_s + kHidden);
    return result;
}

QString lineToSend(const QString &text, qsizetype maxLength)
{
    // Secrets first: one with a "/" in it would lose its first part as a path, and stay.
    return cleanLine(withoutLocalPaths(withoutSecrets(text)), maxLength);
}

QString summaryToSend(const QString &text)
{
    return cleanSummary(withoutLocalPaths(withoutSecrets(text)));
}

namespace
{

// `text` with a line break in the place of what an agent puts around or into a prompt, from
// <system-reminder> to </system-reminder>. In one pass, as a prompt can be 16 MB of them.
QString withoutAdded(const QString &text)
{
    static const QRegularExpression start(
        QStringLiteral(R"(<(system-reminder|local-command-(?:caveat|stdout|stderr))\b[^<>]*>)"));
    QString result;
    QStringList endless; // the names that do not end any more from here on
    qsizetype done = 0;
    // match() with a place to start at would look through the whole text each time.
    for (const QRegularExpressionMatch &match : start.globalMatch(text)) {
        const QString name = match.captured(1);
        if (match.capturedStart() < done || endless.contains(name))
            continue;
        const QString end = u"</"_s + name;
        qsizetype place = match.capturedEnd();
        qsizetype after = -1;
        while (after < 0 && (place = text.indexOf(end, place)) >= 0) {
            place += end.size();
            while (place < text.size() && text[place].isSpace())
                ++place;
            if (place < text.size() && text[place] == u'>')
                after = place + 1;
        }
        if (after < 0) {
            endless.append(name);
            continue;
        }
        result += QStringView(text).sliced(done, match.capturedStart() - done);
        result += u'\n';
        done = after;
    }
    return result + QStringView(text).sliced(done);
}

} // namespace

QString promptTitle(const QString &prompt)
{
    // <pasted_content id="1">, <command-name>: what wraps a text has a "_" or "-" in its name, and
    // what HTML a user writes about has none.
    static const QRegularExpression wrapper(
        QStringLiteral(R"(</?[A-Za-z][A-Za-z0-9]*[_-][A-Za-z0-9_-]*(?:\s[^<>]*)?/?>)"));
    QString text = withoutAdded(prompt);
    text.replace(wrapper, QStringLiteral(" "));
    for (const QStringView line : QStringTokenizer(text, u'\n')) {
        // More than a title takes, also once its paths are only names.
        const QString title = withoutLocalPaths(
            withoutSecrets(line.trimmed().left(kMaxTitleSource).toString()), UnixPaths::OfFiles);
        if (!title.trimmed().isEmpty())
            return shortened(title, kMaxTitle);
    }
    return {};
}

} // namespace highraven
