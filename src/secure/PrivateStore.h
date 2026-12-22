#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

namespace highraven
{

// The small files that hold a secret: the collector's key, and the one for pairing on its own
// machine. Only their owner can read them (platform/core/PrivateFiles.h).

// Replaces the file whole, so that a reader sees the old content or the new one, and makes its
// folder when it is missing. On failure gives false and says why in `error`.
bool writePrivate(const QString &path, const QByteArray &data, QString *error);

// Refuses a file that others can read or change, and a link, which writePrivate() refuses too. On
// Windows a link of the user will do.
std::optional<QByteArray> readPrivate(const QString &path, QString *error);

} // namespace highraven
