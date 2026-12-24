#include "web/WorkingFolder.h"

#include <QCoreApplication>
#include <QDir>
#include <QtLogging>

namespace highraven
{

void leaveSystemFolder()
{
    if (!QDir::setCurrent(QCoreApplication::applicationDirPath()))
        qWarning("web: the program's folder could not be made the working folder");
}

} // namespace highraven
