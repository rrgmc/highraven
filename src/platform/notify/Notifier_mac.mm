#include "platform/notify/Notifier.h"

#include "protocol/NoticeText.h"

#include <atomic>

#import <UserNotifications/UserNotifications.h>

@interface HighravenNotificationDelegate : NSObject <UNUserNotificationCenterDelegate>
- (instancetype)initWithClicked:(std::function<void(const QString &)>)clicked;
@end

@implementation HighravenNotificationDelegate {
    std::function<void(const QString &)> _clicked;
}

- (instancetype)initWithClicked:(std::function<void(const QString &)>)clicked
{
    if ((self = [super init]))
        _clicked = std::move(clicked);
    return self;
}

// Also when the icon's menu is open, which makes us the active app.
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
       willPresentNotification:(UNNotification *)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))done
{
    done(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList);
}

- (void)userNotificationCenter:(UNUserNotificationCenter *)center
    didReceiveNotificationResponse:(UNNotificationResponse *)response
             withCompletionHandler:(void (^)(void))done
{
    if ([response.actionIdentifier isEqualToString:UNNotificationDefaultActionIdentifier]) {
        NSString *session = response.notification.request.content.userInfo[@"session"];
        _clicked(QString::fromNSString(session)); // empty for a notice without one
    }
    done();
}

@end

namespace highraven
{

namespace
{

// Through the UserNotifications framework, which only works in an app bundle. What macOS answers
// comes later and on threads of its own, so it goes to atomics that outlive this object.
class UserNotifications : public Notifier
{
public:
    UserNotifications()
    {
        m_delegate = [[HighravenNotificationDelegate alloc]
            initWithClicked:[this](const QString &session) { clicked(session); }];
        UNUserNotificationCenter *center = UNUserNotificationCenter.currentNotificationCenter;
        // Now, and not later: a click that started this program is told as soon as the event loop
        // runs.
        center.delegate = m_delegate;
        const auto setting = m_setting;
        [center
            requestAuthorizationWithOptions:UNAuthorizationOptionAlert | UNAuthorizationOptionSound
                          completionHandler:^(BOOL granted, NSError *) {
                              *setting = granted ? Setting::On : Setting::Off;
                          }];
    }

    ~UserNotifications() override
    {
        UNUserNotificationCenter.currentNotificationCenter.delegate = nil;
    }

    bool show(const Notice &notice, QString *) override
    {
        UNMutableNotificationContent *content = [UNMutableNotificationContent new];
        content.title = noticeTitle(notice).toNSString();
        content.body = noticeBody(notice).toNSString();
        content.userInfo = @{@"session" : notice.sessionId.toNSString()};
        NSString *name = NSUUID.UUID.UUIDString;
        UNNotificationRequest *request = [UNNotificationRequest requestWithIdentifier:name
                                                                              content:content
                                                                              trigger:nil];
        [UNUserNotificationCenter.currentNotificationCenter
            addNotificationRequest:request
             withCompletionHandler:^(NSError *error) {
                 if (error)
                     qWarning("macOS did not show a notification: %s",
                              error.localizedDescription.UTF8String);
             }];
        return true;
    }

    // As of the last time: macOS answers later.
    Setting setting() override
    {
        const auto setting = m_setting;
        [UNUserNotificationCenter.currentNotificationCenter
            getNotificationSettingsWithCompletionHandler:^(UNNotificationSettings *settings) {
                switch (settings.authorizationStatus) {
                case UNAuthorizationStatusNotDetermined:
                    *setting = Setting::Unknown;
                    break;
                case UNAuthorizationStatusDenied:
                    *setting = Setting::Off;
                    break;
                default:
                    *setting = Setting::On;
                    break;
                }
            }];
        return *setting;
    }

private:
    HighravenNotificationDelegate *m_delegate = nil;
    const std::shared_ptr<std::atomic<Setting>> m_setting =
        std::make_shared<std::atomic<Setting>>(Setting::Unknown);
};

} // namespace

std::unique_ptr<Notifier> makeNotifier()
{
    return std::make_unique<UserNotifications>();
}

} // namespace highraven
