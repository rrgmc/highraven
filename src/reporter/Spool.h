#pragma once

#include "reporter/HandOver.h"

#include <QList>
#include <QString>

#include <optional>

namespace highraven
{

class AppPaths;

// The events that hooks could not hand over, one file each: <time>-<id>.json, whose names sort in
// the order the events came in. The hook writes them (hook/HookSpool.h), and Reporter too, for the
// events it has not finished when it stops.
class Spool
{
public:
    struct File {
        QString path;
        QString id;
        qint64 time = 0; // microseconds since 1970, when the event's hook started
    };

    explicit Spool(const AppPaths &paths);

    // The whole files, oldest first. A file that its hook was killed over, before it got its name,
    // is among them after a minute.
    QList<File> files() const;
    // Nothing when the file cannot be opened now.
    static std::optional<QByteArray> read(const File &file);
    static bool remove(const File &file);
    // `file` gets what it wrote.
    bool write(const HandOver &event, QString *error, File *file = nullptr) const;

private:
    QString m_folder;
};

} // namespace highraven
