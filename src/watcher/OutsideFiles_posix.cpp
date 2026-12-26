#include "watcher/OutsideFiles.h"

namespace highraven
{

QString serverOfDrive(const QString & /*path*/)
{
    return {}; // a server is in a folder like any other, and nobody signs in by looking
}

bool openShared(QFile &file)
{
    return openFile(file); // nothing is in the way of a rename
}

} // namespace highraven
