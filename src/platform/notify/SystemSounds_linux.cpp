#include "platform/notify/SystemSounds.h"

namespace highraven
{

using namespace Qt::StringLiterals;

// Of freedesktop.org's sound naming specification. The desktop's sound theme has them, or not.
const QList<SystemSound> &systemSounds()
{
    static const QList<SystemSound> sounds{
        {u"bell"_s, u"Bell"_s},
        {u"complete"_s, u"Complete"_s},
        {u"dialog-information"_s, u"Information"_s},
        {u"dialog-warning"_s, u"Warning"_s},
        {u"message-new-email"_s, u"Mail"_s},
    };
    return sounds;
}

} // namespace highraven
