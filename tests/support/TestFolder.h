#pragma once

#include <QHash>
#include <QLockFile>
#include <QString>
#include <QTemporaryDir>

#include <memory>
#include <vector>

namespace highraven
{

// A temporary folder for a test copy of our programs. Such a copy gets its ports from the name of
// its data folder, and another program of the computer can have them, so this is one whose ports
// are free. They stay this folder's as long as it lives, also for tests that run at the same time.
//
// Every data folder that a collector or Reporter runs in needs ports kept so, by the constructor or
// by data(): a collector of another one could take a kept folder's discovery port, between the look
// that it is free and the start of the collector that it is for, and answer in its place.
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

    // Another data folder in it, named `name`, with ports kept as well. Always the same one for a
    // name: usually filePath(name), else a folder of that name one level further down, when the
    // ports of that one are another's.
    QString data(const QString &name) const;

private:
    std::unique_ptr<QTemporaryDir> m_folder;
    // The data folders by name, and the locks that keep their ports.
    mutable QHash<QString, QString> m_data;
    mutable std::vector<std::unique_ptr<QLockFile>> m_ports;
};

} // namespace highraven
