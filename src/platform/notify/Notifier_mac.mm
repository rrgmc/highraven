#include "platform/notify/Notifier.h"

#include "protocol/NoticeText.h"

#include <atomic>

#import <UserNotifications/UserNotifications.h>

@interface HighravenNotificationDelegate : NSObject <UNUserNotificationCenterDelegate>
- (instancetype)initWithClicked:(std::function<void(const QString &)>)clicked
                      dismissed:(std::function<void(const QString &)>)dismissed;
// Tells nothing any more. In the main thread, as both are told there.
- (void)forget;
@end

@implementation HighravenNotificationDelegate {
    std::function<void(const QString &)> _clicked;
    std::function<void(const QString &)> _dismissed;
}

- (instancetype)initWithClicked:(std::function<void(const QString &)>)clicked
                      dismissed:(std::function<void(const QString &)>)dismissed
{
    if ((self = [super init])) {
        _clicked = std::move(clicked);
        _dismissed = std::move(dismissed);
    }
    return self;
}

- (void)forget
{
    _clicked = nullptr;
    _dismissed = nullptr;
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
        const QString sessionId = QString::fromNSString(session); // empty without one
        // macOS does not say in which thread it calls this, and the notifier ends in the main one.
        dispatch_async(dispatch_get_main_queue(), ^{
            if (self->_clicked)
                self->_clicked(sessionId);
        });
    } else if ([response.actionIdentifier isEqualToString:UNNotificationDismissActionIdentifier]) {
        const QString name = QString::fromNSString(response.notification.request.identifier);
        dispatch_async(dispatch_get_main_queue(), ^{
            if (self->_dismissed)
                self->_dismissed(name);
        });
    }
    done();
}

@end

namespace highraven
{

namespace
{

// Of all our notifications: macOS tells of a dismissal only for a category that asks for it.
NSString *const kCategory = @"notice";

// Through the UserNotifications framework, which only works in an app bundle. What macOS answers
// comes later and on threads of its own, so it goes to atomics that outlive this object.
class UserNotifications : public Notifier
{
public:
    UserNotifications()
    {
        m_delegate = [[HighravenNotificationDelegate alloc]
            initWithClicked:[this](const QString &session) { clicked(session); }
            dismissed:[this](const QString &name) { dismissed(name); }];
        UNUserNotificationCenter *center = UNUserNotificationCenter.currentNotificationCenter;
        // Now, and not later: a click that started this program is told as soon as the event loop
        // runs.
        center.delegate = m_delegate;
        UNNotificationCategory *category = [UNNotificationCategory
            categoryWithIdentifier:kCategory
                           actions:@[]
                 intentIdentifiers:@[]
                           options:UNNotificationCategoryOptionCustomDismissAction];
        [center setNotificationCategories:[NSSet setWithObject:category]];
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
        [m_delegate forget]; // a click may be on its way
    }

    bool show(const Notice &notice, const QString &name, QString *) override
    {
        UNMutableNotificationContent *content = [UNMutableNotificationContent new];
        content.title = noticeTitle(notice).toNSString();
        content.body = noticeBody(notice).toNSString();
        content.categoryIdentifier = kCategory;
        content.userInfo = @{@"session" : notice.sessionId.toNSString()};
        UNNotificationRequest *request =
            [UNNotificationRequest requestWithIdentifier:name.toNSString()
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

    void withdraw(const QStringList &names) override
    {
        NSMutableArray<NSString *> *all = [NSMutableArray new];
        for (const QString &name : names)
            [all addObject:name.toNSString()];
        [UNUserNotificationCenter.currentNotificationCenter
            removeDeliveredNotificationsWithIdentifiers:all];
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
