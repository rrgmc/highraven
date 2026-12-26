#include "watcher/ClaudeDesktop.h"

#include <QDir>

namespace highraven
{

using namespace Qt::StringLiterals;

// The app is a packaged one, so Windows puts what it makes in these two folders into its package's
// private ones instead, where a program outside the package has to look (docs/platforms.md, "The
// Desktop app's private folders"). What was there before the package came stays in the usual ones.
QStringList claudeAppPlaces()
{
    QStringList places;
    const QString roaming = QDir::fromNativeSeparators(qEnvironmentVariable("APPDATA"));
    if (!roaming.isEmpty())
        places.append(roaming);
    const QString local = QDir::fromNativeSeparators(qEnvironmentVariable("LOCALAPPDATA"));
    if (local.isEmpty())
        return places;
    places.append(local);
    // The package's name ends in a hash of who signed it.
    const QString packages = local + u"/Packages"_s;
    const QStringList names =
        QDir(packages).entryList({u"Claude_*"_s}, QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &name : names) {
        for (const QString &kind : {u"Roaming"_s, u"Local"_s})
            places.append(packages + u'/' + name + u"/LocalCache/"_s + kind);
    }
    return places;
}

} // namespace highraven
