#pragma once

#include <QByteArray>
#include <QString>

namespace highraven
{

// Replaces a file in a private folder (platform/core/PrivateFiles.h) so that a reader sees the old
// content or the new one, never half of it, and only the owner can read it. On failure gives false
// and says why in `error`, which may be null. A reader that holds the old file open on Windows is
// waited for, half a second at most.
bool writePrivateFile(const QString &path, const QByteArray &data, QString *error = nullptr);

} // namespace highraven
