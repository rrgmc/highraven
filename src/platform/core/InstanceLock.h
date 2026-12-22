#pragma once

#include "platform/core/AppPaths.h"

#include <QString>

namespace highraven
{

// Lets one copy of an app run for the same user and data folder: a tray program and its headless
// twin take the same lock. The system holds it, so it goes when the process ends, however it ends.
// The file stays behind, and means nothing by itself.
class InstanceLock
{
public:
    enum class Result {
        Taken,
        AlreadyRunning, // another process, or another InstanceLock, has it
        Failed          // the folder or the file cannot be used: see errorString()
    };

    InstanceLock(const AppPaths &paths, App app);
    // The one in that folder, for an app of before (OldNames.h).
    explicit InstanceLock(const QString &folder);
    ~InstanceLock();
    Q_DISABLE_COPY_MOVE(InstanceLock)

    // Makes the app's private folder when it is missing, and tries the lock, for 50 ms at most: a
    // hook that looks whether Watcher runs can hold it for a moment.
    Result take();
    // Whether somebody has it, by one try that waits for nothing and makes no folder. It can be a
    // hook that only looks.
    static bool isTaken(const AppPaths &paths, App app);
    // Also done by the destructor.
    void release();

    QString errorString() const { return m_error; }

private:
    Result takeFile(); // one per system

    QString m_folder;
    QString m_file;
    QString m_error;
    qintptr m_handle = -1;
};

} // namespace highraven
