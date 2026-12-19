#pragma once

#include <QString>
#include <QTemporaryDir>

#include <memory>

namespace highraven
{

// A temporary folder for a test copy of our programs. Such a copy gets its ports from the name of
// its data folder, and another program of the computer can have them, so this is one whose ports
// are free.
class TestFolder
{
public:
    // `data` is the data folder's name in it; empty when it is the data folder itself.
    explicit TestFolder(const QString &data = {});

    QString path() const { return m_folder->path(); }
    QString filePath(const QString &name) const { return m_folder->filePath(name); }

private:
    std::unique_ptr<QTemporaryDir> m_folder;
};

} // namespace highraven
