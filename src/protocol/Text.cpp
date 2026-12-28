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

// Whether a character shows nothing, or changes the order in which the others show, so that a text
// could read differently from what it holds. Not the two that join letters and emoji or keep them
// apart (U+200C and U+200D).
bool isHidden(char32_t c)
{
    return c == 0xad || c == 0x34f || c == 0x61c || c == 0x115f || c == 0x1160 || c == 0x17b4 ||
           c == 0x17b5 || c == 0x180e || c == 0x200b || c == 0x200e || c == 0x200f ||
           (c >= 0x202a && c <= 0x202e) || (c >= 0x2060 && c <= 0x206f) || c == 0x3164 ||
           c == 0xfeff || c == 0xffa0 || (c >= 0xfff9 && c <= 0xfffb) ||
           (c >= 0xe0000 && c <= 0xe007f);
}

QString withoutHidden(const QString &text)
{
    QString kept;
    kept.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        const bool isPair =
            text[i].isHighSurrogate() && i + 1 < text.size() && text[i + 1].isLowSurrogate();
        const char32_t c =
            isPair ? QChar::surrogateToUcs4(text[i], text[i + 1]) : char32_t(text[i].unicode());
        if (!isHidden(c))
            kept += QStringView(text).sliced(i, isPair ? 2 : 1);
        if (isPair)
            ++i;
    }
    return kept;
}

// What a line to read is made of.
QString shown(const QString &text)
{
    return withoutHidden(withoutControls(text)).simplified();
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
    return cutTo(shown(text), maxLength);
}

QString cleanSummary(const QString &text)
{
    QStringList lines;
    for (const QStringView part : QStringTokenizer(text, u'\n')) {
        QString line = shown(part.toString());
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
