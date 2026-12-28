#include "platform/notify/SystemSounds.h"

#include <QDir>

namespace highraven
{

using namespace Qt::StringLiterals;

// The alert sounds of macOS, which a notification can name by their files, without the ending.
const QList<SystemSound> &systemSounds()
{
    static const QList<SystemSound> sounds = [] {
        QList<SystemSound> found;
        const QFileInfoList files =
            QDir(u"/System/Library/Sounds"_s).entryInfoList({u"*.aiff"_s}, QDir::Files, QDir::Name);
        for (const QFileInfo &file : files)
            found.append({file.completeBaseName(), file.completeBaseName()});
        return found;
    }();
    return sounds;
}

} // namespace highraven
