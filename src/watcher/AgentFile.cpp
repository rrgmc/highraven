#include "watcher/AgentFile.h"

#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace highraven
{

namespace
{

// How often the file is read again because something else wrote it meanwhile.
constexpr int kTries = 5;

const QByteArray kEmpty = QByteArrayLiteral("{\n}\n");

} // namespace

FileChange changeAgentFile(const QString &file, const FileEdit &edit,
                           void (*beforeWriting)(const QString &file))
{
    const auto failed = [&file](const QString &reason) {
        return FileChange{false,
                          QDir::toNativeSeparators(file) + QStringLiteral(" was not changed: ") +
                              reason,
                          {}};
    };
    if (!QFileInfo(QFileInfo(file).path()).isDir())
        return failed(QStringLiteral("there is no such folder"));
    for (int i = 0; i < kTries; ++i) {
        QFile now(file);
        const bool exists = now.exists();
        if (exists && !now.open(QIODevice::ReadOnly))
            return failed(now.errorString());
        const QByteArray before = exists ? now.readAll() : QByteArray();
        now.close();

        QString error;
        const bool empty = before.trimmed().isEmpty();
        const auto after = edit(empty ? kEmpty : before, &error);
        if (!after)
            return failed(error);
        if (*after == before || (empty && *after == kEmpty))
            return {};

        if (beforeWriting)
            beforeWriting(file);
        FileChange result;
        result.changed = true;
        if (exists) {
            result.backup = file + QDateTime::currentDateTime().toString(
                                       QStringLiteral("'.'yyyyMMdd-HHmmss'.highraven-backup'"));
            // This folder is not one of ours, so on Windows it does not keep the copy private.
            if (!writePrivateFile(result.backup, before, &error) ||
                !makePrivate(result.backup, &error))
                return failed(QStringLiteral("the copy of it cannot be written: ") + error);
        }
        QSaveFile next(file); // keeps the mode that the file has
        if (!next.open(QIODevice::WriteOnly) || next.write(*after) != after->size())
            return failed(next.errorString());
        // The agent writes this file too. The last look is right before the change, so what it
        // wrote meanwhile is not lost.
        QFile again(file);
        const bool same = again.open(QIODevice::ReadOnly) ? again.readAll() == before
                                                          : !exists && !again.exists();
        again.close();
        if (same)
            return next.commit() ? result : failed(next.errorString());
        next.cancelWriting();
        if (exists)
            QFile::remove(result.backup);
    }
    return failed(QStringLiteral("something else keeps writing to it"));
}

} // namespace highraven
