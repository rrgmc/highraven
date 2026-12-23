#include "watcher/OutsideFiles.h"

#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <optional>

namespace highraven
{

namespace
{

// `path` without what Windows puts before a long one: //?/C:/a is C:/a, and //?/UNC/server/share is
// //server/share. Nothing for a device, such as //./pipe/a.
std::optional<QString> plainPath(const QString &path)
{
    // Not with QDir, which takes some of these beginnings away unseen.
    const QString clean = QString(path).replace(u'\\', u'/');
    if (clean.startsWith(QLatin1StringView("//./")) || clean.startsWith(QLatin1StringView("/?\?/")))
        return std::nullopt;
    if (!clean.startsWith(QLatin1StringView("//?/")))
        return clean;
    const QString rest = clean.sliced(4);
    if (rest.startsWith(QLatin1StringView("UNC/"), Qt::CaseInsensitive))
        return QStringLiteral("//") + rest.sliced(4);
    if (rest.size() >= 2 && rest[1] == u':')
        return rest;
    return std::nullopt;
}

} // namespace

QString serverOf(const QString &path)
{
    const QString plain = plainPath(path).value_or(QString());
    if (!plain.startsWith(QLatin1StringView("//")))
        return serverOfDrive(plain);
    // //server@SSL@8443/share is the same server, by another way.
    return plain.section(u'/', 2, 2).section(u'@', 0, 0).toLower();
}

bool isElsewhere(const QString &path, const QStringList &places)
{
    const auto plain = plainPath(path);
    if (!plain)
        return true;
    const QString server = serverOf(*plain);
    if (server.isEmpty())
        return plain->startsWith(QLatin1StringView("//")); // ///server is one too
    return std::none_of(places.begin(), places.end(),
                        [&server](const QString &place) { return serverOf(place) == server; });
}

bool openFile(QFile &file, QIODevice::OpenMode how)
{
    return QFileInfo(file.fileName()).isFile() && file.open(how);
}

} // namespace highraven
