#pragma once

#include <QLockFile>
#include <QString>
#include <QTemporaryDir>

#include <memory>

namespace highraven
{

// A temporary folder for a test copy of our programs. Such a copy gets its ports from the name of
// its data folder, and another program of the computer can have them, so this is one whose ports
// are free. They stay this folder's as long as it lives, also for tests that run at the same time.
class TestFolder
{
public:
    // `data` is the data folder's name in it; empty when it is the data folder itself.
    explicit TestFolder(const QString &data = {});
    // Warns when the folder cannot be removed: something of the test still has a file open in it.
    ~TestFolder();
    TestFolder(const TestFolder &) = delete;
    TestFolder &operator=(const TestFolder &) = delete;

    QString path() const { return m_folder->path(); }
    QString filePath(const QString &name) const { return m_folder->filePath(name); }

private:
    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<QLockFile> m_ports;
};

} // namespace highraven
