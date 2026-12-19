#pragma once

#include <QString>

namespace highraven
{

// Making texts of a session short enough, and clean enough, to leave the machine.

// The longest title taken from a prompt, and the longest summary or question, in characters.
inline constexpr int kMaxTitle = 80;
inline constexpr int kMaxLine = 300;

// `text` without the space around it, and cut to `length` characters with "…" when it is longer.
QString shortened(const QString &text, int length);

// `text` as one line of at most kMaxLine characters: every run of white space becomes one space.
QString cleanLine(const QString &text);

// `text` with every absolute local path replaced by its last part: "edits F:\src\app\main.go"
// becomes "edits main.go". URLs, relative paths and paths under ~ stay.
QString withoutLocalPaths(const QString &text);

// The title a prompt gives its session: its first line with something in it, without the tags that
// the agent wraps around pasted text and commands, and without the blocks it adds itself. Empty
// when nothing is left. A title gives itself.
QString promptTitle(const QString &prompt);

} // namespace highraven
