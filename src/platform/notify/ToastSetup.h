#pragma once

#include "platform/core/UserRegistry.h"
#include "platform/notify/Notifier.h"
#include "platform/notify/SystemSounds.h"
#include "protocol/Notice.h"

#include <QString>

namespace highraven
{

// What Windows needs to know of us, and what it gets to show, apart from the calls themselves.
namespace toast
{

// Our app ID, which names the notifications in the notification center and in the settings.
extern const QString kAppId;
// The group of all our toasts, which Windows wants beside the tag to take one away.
extern const QString kGroup;

// What Windows knows a notification by: `name` can be longer than the 16 characters that every
// Windows 10 takes.
QString tag(const QString &name);

// Registers the app ID, and the program that opens our addresses (SessionLink.h). To be done before
// the first toast: Windows remembers the name from that one for good.
bool registerApp(UserRegistry &registry, const QString &uiProgram, QString *error);

// The toast as XML, with the lines of noticeLines(). A click opens the session's address. The file
// `picture`, of the project and the status, shows at the left of the text. The action is in the
// menu of a right click, as a button would make the toast higher. Windows opens its link itself.
// `sound` is one of SystemSounds.h, and empty for none.
QString xml(const Notice &notice, const NoticeAction &action = {}, const QString &picture = {},
            const QString &sound = kDefaultSound);

} // namespace toast

} // namespace highraven
