#pragma once

#include <QString>

namespace highraven
{

// The longest question and summary, and the longest title, in characters.
inline constexpr qsizetype kMaxLine = 300;
inline constexpr qsizetype kMaxTitle = 80;

// `text` as one line of at most `maxLength` characters: runs of white space become one space, the
// ends are trimmed, control characters are dropped, and a longer line is cut, ending in "…". Doing
// it again changes nothing, so both sides of a connection can.
QString cleanLine(const QString &text, qsizetype maxLength = kMaxLine);

// `text` without control characters and the white space around it, cut to `maxLength` characters.
// For names, IDs and folders.
QString cleanName(const QString &text, qsizetype maxLength);

} // namespace highraven
