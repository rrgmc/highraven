#pragma once

#include <QList>
#include <QString>

namespace highraven
{

// A sound that a notification can make on this system. An empty name is none at all.
struct SystemSound {
    QString name; // as this system knows it, and as ui/notices.json has it
    QString text; // for the user
};

// The usual one of the system.
extern const QString kDefaultSound;

// The others, which the system's own code knows how to name.
const QList<SystemSound> &systemSounds();

// What to play for a name: the usual one for a name that this system does not know.
QString knownSound(const QString &name);

} // namespace highraven
