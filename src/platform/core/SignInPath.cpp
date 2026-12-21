#include "platform/core/SignInPath.h"

#include <QStringList>

#include <utility>

namespace highraven
{

namespace
{

QString withoutClosingSlash(QString folder)
{
    while (folder.size() > 1 && (folder.endsWith(u'/') || folder.endsWith(u'\\')))
        folder.chop(1);
    return folder;
}

} // namespace

QString mergedPath(const QString &current, const QString &fresh, QChar separator,
                   Qt::CaseSensitivity sensitivity)
{
    QStringList folders = current.split(separator, Qt::SkipEmptyParts);
    QStringList known;
    for (const QString &folder : std::as_const(folders))
        known.append(withoutClosingSlash(folder));
    for (const QString &folder : fresh.split(separator, Qt::SkipEmptyParts)) {
        const QString key = withoutClosingSlash(folder);
        if (known.contains(key, sensitivity))
            continue;
        known.append(key);
        folders.append(folder);
    }
    return folders.join(separator);
}

} // namespace highraven
