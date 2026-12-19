#include "platform/core/Programs.h"

#include <QCoreApplication>

namespace highraven
{

QString programFile(const QString &name)
{
    return QCoreApplication::applicationDirPath() + u'/' + name + QStringLiteral(".exe");
}

} // namespace highraven
