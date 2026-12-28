#pragma once

#include <QString>

namespace highraven
{

// The longest question and the longest title, in characters.
inline constexpr qsizetype kMaxLine = 300;
inline constexpr qsizetype kMaxTitle = 80;
// The longest summary, in characters and in lines.
inline constexpr qsizetype kMaxSummary = 600;
inline constexpr qsizetype kMaxSummaryLines = 8;

// `text` as one line of at most `maxLength` characters: runs of white space become one space, the
// ends are trimmed, control characters and hidden ones are dropped, and a longer line is cut,
// ending in "…". Hidden are those that show nothing or turn the order of the others around, so that
// a text could read differently from what it holds. Doing it again changes nothing, so both sides
// of a connection can.
QString cleanLine(const QString &text, qsizetype maxLength = kMaxLine);

// `text` as the few lines of a summary: each cleaned as cleanLine() does, without the empty ones
// and the marks around a block of code. A line that starts with "-", "*" or "•" and a space is a
// bullet, and starts with "• " here, so that the lines stay apart where simplified() makes one of
// them. What is too much is cut, ending in "…". Doing it again changes nothing.
QString cleanSummary(const QString &text);

// `text` without control characters and the white space around it, cut to `maxLength` characters.
// For names, IDs and folders, which stay as they are otherwise: a hidden character is part of them.
QString cleanName(const QString &text, qsizetype maxLength);

} // namespace highraven
