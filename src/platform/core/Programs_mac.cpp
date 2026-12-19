#include "platform/core/Programs.h"

#include <QCoreApplication>
#include <QFileInfo>

namespace highraven
{

QString programFile(const QString &name)
{
    static const QString inside = QStringLiteral(".app/Contents/MacOS");
    QString folder = QCoreApplication::applicationDirPath();
    if (folder.endsWith(inside)) {
        folder.chop(inside.size());
        folder = QFileInfo(folder).path();
    }
    const QString bundled = folder + u'/' + name + inside + u'/' + name;
    return QFileInfo::exists(bundled) ? bundled : folder + u'/' + name;
}

} // namespace highraven
