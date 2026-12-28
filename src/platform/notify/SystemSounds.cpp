#include "platform/notify/SystemSounds.h"

#include <algorithm>

namespace highraven
{

const QString kDefaultSound = QStringLiteral("default");

QString knownSound(const QString &name)
{
    const QList<SystemSound> &sounds = systemSounds();
    const bool isKnown =
        name.isEmpty() || std::ranges::find(sounds, name, &SystemSound::name) != sounds.end();
    return isKnown ? name : kDefaultSound;
}

} // namespace highraven
