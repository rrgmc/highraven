#pragma once

#include "protocol/Text.h"

#include <QJsonValue>
#include <QString>
#include <QStringList>

namespace highraven
{

// Making texts of a session short enough, and clean enough, to leave the machine. cleanLine() and
// the longest title and line are the protocol's.

// `text` without the space around it, and cut to `length` characters with "…" when it is longer.
QString shortened(const QString &text, qsizetype length);

// `text` with every absolute local path replaced by its last part: "edits F:\src\app\main.go"
// becomes "edits main.go". URLs, relative paths and paths under ~ stay.
QString withoutLocalPaths(const QString &text);

// The names of the answers that `options` offers, which are texts or have a "label". What they mean
// stays on this machine.
QStringList optionNames(const QJsonValue &options);

// The title a prompt gives its session: its first line with something in it, without the tags that
// the agent wraps around pasted text and commands, and without the blocks it adds itself. Empty
// when nothing is left. A title gives itself.
QString promptTitle(const QString &prompt);

} // namespace highraven
