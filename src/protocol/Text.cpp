#include "protocol/Text.h"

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

} // namespace

QString cleanLine(const QString &text, qsizetype maxLength)
{
    const QString line = withoutControls(text).simplified();
    if (firstCharacters(line, maxLength).size() == line.size())
        return line;
    return firstCharacters(line, maxLength - 1).trimmed() + QStringLiteral("…");
}

QString cleanName(const QString &text, qsizetype maxLength)
{
    return firstCharacters(withoutControls(text).trimmed(), maxLength).trimmed();
}

} // namespace highraven
