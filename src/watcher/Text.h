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
enum class UnixPaths {
    All,
    OfFiles // only in the folders where people and systems keep files: "GET /api/users" stays
};
QString withoutLocalPaths(const QString &text, UnixPaths which = UnixPaths::All);

// `text` with "[secret]" in the place of what has the form of a known kind of key or token, of a
// password in a URL, or of a value given to a name such as API_KEY=. No more than that: nothing
// finds every secret.
QString withoutSecrets(const QString &text);

// `text` as one line that may leave the machine: without secrets and local paths, and cut to
// `maxLength`. Everything that a session, its agent or I wrote goes through this, but for titles
// and the names of answers (optionNames), which call withoutSecrets() themselves.
QString lineToSend(const QString &text, qsizetype maxLength = kMaxLine);

// The same for a summary, which can have a few lines and bullets.
QString summaryToSend(const QString &text);

// The names of the answers that `options` offers, which are texts or have a "label". What they mean
// stays on this machine.
QStringList optionNames(const QJsonValue &options);

// The title a prompt gives its session: its first line with something in it, without the tags that
// the agent wraps around pasted text and commands, without the blocks it adds itself, without
// secrets, and with local paths as withoutLocalPaths() has them. Empty when nothing is left. A
// title gives itself.
QString promptTitle(const QString &prompt);

} // namespace highraven
