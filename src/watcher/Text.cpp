#include "watcher/Text.h"

#include "protocol/Event.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QStringTokenizer>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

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
        names.append(withoutLocalPaths(option.isString() ? option.toString()
                                                         : option["label"_L1].toString()));
    return cleanOptions(names);
}

QString withoutLocalPaths(const QString &text)
{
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

QString promptTitle(const QString &prompt)
{
    static const QRegularExpression added(
        QStringLiteral(R"(<(system-reminder|local-command-(?:caveat|stdout|stderr))\b[^<>]*>)"
                       R"(.*?</\1\s*>)"),
        QRegularExpression::DotMatchesEverythingOption);
    // <pasted_content id="1">, <command-name>: what wraps a text has a "_" or "-" in its name, and
    // what HTML a user writes about has none.
    static const QRegularExpression wrapper(
        QStringLiteral(R"(</?[A-Za-z][A-Za-z0-9]*[_-][A-Za-z0-9_-]*(?:\s[^<>]*)?/?>)"));
    QString text = prompt;
    text.replace(added, QStringLiteral("\n"));
    text.replace(wrapper, QStringLiteral(" "));
    for (const QStringView line : QStringTokenizer(text, u'\n')) {
        if (const QStringView trimmed = line.trimmed(); !trimmed.isEmpty())
            return shortened(trimmed.toString(), kMaxTitle);
    }
    return {};
}

} // namespace highraven
