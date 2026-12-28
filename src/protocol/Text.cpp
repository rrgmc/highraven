#include "protocol/Text.h"

#include <QStringList>
#include <QStringTokenizer>

namespace highraven
{

namespace
{

// The first `count` characters. A character outside the basic plane takes two places in a QString
// and is never cut in half.
QString firstCharacters(const QString &text, qsizetype count)
{
    if (text.size() <= count)
        return text;
    qsizetype end = 0;
    for (; count > 0 && end < text.size(); --count)
        end += text[end].isHighSurrogate() && end + 1 < text.size() ? 2 : 1;
    return text.first(end);
}

QString withoutControls(const QString &text)
{
    QString kept;
    kept.reserve(text.size());
    for (const QChar c : text) {
        if (c.category() != QChar::Other_Control || c.isSpace())
            kept += c;
    }
    return kept;
}

QString cutTo(const QString &text, qsizetype maxLength)
{
    if (firstCharacters(text, maxLength).size() == text.size())
        return text;
    return firstCharacters(text, maxLength - 1).trimmed() + QStringLiteral("…");
}

} // namespace

QString cleanLine(const QString &text, qsizetype maxLength)
{
    return cutTo(withoutControls(text).simplified(), maxLength);
}

QString cleanSummary(const QString &text)
{
    QStringList lines;
    for (const QStringView part : QStringTokenizer(text, u'\n')) {
        QString line = withoutControls(part.toString()).simplified();
        if (line.startsWith(u"- ") || line.startsWith(u"* "))
            line[0] = u'•';
        if (line.isEmpty() || line == u"-" || line == u"*" || line == u"•" ||
            line.startsWith(u"```")) // an agent can put its reply in a block of code
            continue;
        if (lines.size() == kMaxSummaryLines) {
            if (!lines.last().endsWith(u'…'))
                lines.last() += QStringLiteral(" …");
            break;
        }
        lines.append(line);
    }
    return cutTo(lines.join(u'\n'), kMaxSummary);
}

QString cleanName(const QString &text, qsizetype maxLength)
{
    return firstCharacters(withoutControls(text).trimmed(), maxLength).trimmed();
}

} // namespace highraven
