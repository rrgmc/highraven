#include "platform/notify/SystemSounds.h"

namespace highraven
{

using namespace Qt::StringLiterals;

// The short ones of those that Windows has for toasts. It takes files only from a packaged app.
const QList<SystemSound> &systemSounds()
{
    static const QList<SystemSound> sounds{
        {u"Notification.IM"_s, u"Instant message"_s},
        {u"Notification.Mail"_s, u"Mail"_s},
        {u"Notification.Reminder"_s, u"Reminder"_s},
        {u"Notification.SMS"_s, u"Text message"_s},
    };
    return sounds;
}

} // namespace highraven
