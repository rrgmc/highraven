#pragma once

#include <QByteArray>
#include <QString>

#include <functional>
#include <optional>

namespace highraven
{

// What a change of a file made of it, or why there was none.
struct FileChange {
    bool changed = false;
    QString error;  // why nothing was done; empty when all is well
    QString backup; // a copy of the file as it was, when there was one and it has changed
};

// The text of a file with a change in it, or as it is. Nothing, with a reason, when it cannot be.
using FileEdit = std::function<std::optional<QByteArray>(const QByteArray &text, QString *error)>;

// Changes a JSON file of an agent, which the agent writes too: `edit` is called again when it did
// so meanwhile. A file that is empty or not there is given to `edit` as an empty object, and is
// written only when that becomes more. Its folder has to be there.
FileChange changeAgentFile(const QString &file, const FileEdit &edit,
                           void (*beforeWriting)(const QString &file) = nullptr);

} // namespace highraven
