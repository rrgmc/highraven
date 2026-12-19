#include "reporter/ToolPaths.h"

#include <QDir>

namespace highraven
{

namespace
{

bool isDrive(QChar c)
{
    return (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z');
}

} // namespace

QString nativePath(const QString &path, const QString &base)
{
    if (path.size() >= 2 && path[0] == u'/' && isDrive(path[1]) &&
        (path.size() == 2 || path[2] == u'/'))
        return path[1].toUpper() + QStringLiteral(":/") + path.mid(3);
    const QString result = QDir::fromNativeSeparators(path);
    if (result.startsWith(u'/') && !result.startsWith(QLatin1StringView("//")) &&
        base.size() >= 2 && base[1] == u':')
        return base.first(2) + result;
    return result;
}

} // namespace highraven
