#include "platform/notify/Notifier.h"
#include "platform/notify/SystemSounds.h"

#include "protocol/NoticeText.h"

#include <QMutex>

#include <atomic>
#include <memory>

#import <UserNotifications/UserNotifications.h>

namespace
{

// The only action of our notifications.
NSString *const kOpen = @"open";

} // namespace

@interface HighravenNotificationDelegate : NSObject <UNUserNotificationCenterDelegate>
- (instancetype)initWithClicked:(std::function<void(const QString &)>)clicked
                          acted:(std::function<void(const QString &, const QString &)>)acted
                      dismissed:(std::function<void(const QString &)>)dismissed;
// Tells nothing any more. In the main thread, as all are told there.
- (void)forget;
@end

@implementation HighravenNotificationDelegate {
    std::function<void(const QString &)> _clicked;
    std::function<void(const QString &, const QString &)> _acted;
    std::function<void(const QString &)> _dismissed;
}

- (instancetype)initWithClicked:(std::function<void(const QString &)>)clicked
                          acted:(std::function<void(const QString &, const QString &)>)acted
                      dismissed:(std::function<void(const QString &)>)dismissed
{
    if ((self = [super init])) {
        _clicked = std::move(clicked);
        _acted = std::move(acted);
        _dismissed = std::move(dismissed);
    }
    return self;
}

- (void)forget
{
    _clicked = nullptr;
    _acted = nullptr;
    _dismissed = nullptr;
}

// Also when the icon's menu is open, which makes us the active app.
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
       willPresentNotification:(UNNotification *)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))done
{
    done(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList |
         UNNotificationPresentationOptionSound); // of one that has a sound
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
    } else if ([response.actionIdentifier isEqualToString:kOpen]) {
        NSDictionary *info = response.notification.request.content.userInfo;
        const QString sessionId = QString::fromNSString(info[@"session"]);
        const QString link = QString::fromNSString(info[@"link"]);
        dispatch_async(dispatch_get_main_queue(), ^{
            if (self->_acted)
                self->_acted(sessionId, link);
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

// Of our notifications without an action: macOS tells of a dismissal only for a category that asks
// for it.
NSString *const kCategory = @"notice";

UNNotificationCategory *category(NSString *identifier, NSArray<UNNotificationAction *> *actions)
{
    return [UNNotificationCategory
        categoryWithIdentifier:identifier
                       actions:actions
             intentIdentifiers:@[]
                       options:UNNotificationCategoryOptionCustomDismissAction];
}

// Null without a file, or when macOS does not take it. macOS moves the file to a place of its own.
UNNotificationAttachment *attachment(const QString &file)
{
    if (file.isEmpty())
        return nil;
    NSError *error = nil;
    UNNotificationAttachment *made =
        [UNNotificationAttachment attachmentWithIdentifier:@"picture"
                                                       URL:[NSURL fileURLWithPath:file.toNSString()]
                                                   options:nil
                                                     error:&error];
    if (!made)
        qWarning("macOS did not take the picture of a notification: %s",
                 error.localizedDescription.UTF8String);
    return made;
}

// macOS finds the file in its own folder, and would play another sound for a name without one.
UNNotificationSound *systemSound(const QString &sound)
{
    const QString name = knownSound(sound);
    if (name.isEmpty())
        return nil;
    if (name == kDefaultSound)
        return UNNotificationSound.defaultSound;
    return [UNNotificationSound soundNamed:name.toNSString()];
}

// The categories that macOS knows of us. An action belongs to a category, with its text, so each
// text has one of its own. Those of an earlier run stay, as its notifications may still show.
class Categories
{
public:
    Categories() { m_known[kCategory] = category(kCategory, @[]); }

    // The one of notifications with this action.
    NSString *of(const NoticeAction &action)
    {
        if (action.isEmpty())
            return kCategory;
        NSString *text = action.text.toNSString();
        NSString *identifier = [@"notice.open." stringByAppendingString:text];
        const QMutexLocker lock(&m_mutex);
        if (!m_known[identifier]) {
            // Without an option, as macOS would else bring us to the front before the other app.
            m_known[identifier] =
                category(identifier, @[ [UNNotificationAction
                                         actionWithIdentifier:kOpen
                                                        title:text
                                                      options:UNNotificationActionOptionNone] ]);
            tell();
        }
        return identifier;
    }

    void add(NSSet<UNNotificationCategory *> *earlier)
    {
        const QMutexLocker lock(&m_mutex);
        for (UNNotificationCategory *one in earlier) {
            if (!m_known[one.identifier])
                m_known[one.identifier] = one;
        }
        tell();
    }

private:
    void tell() const
    {
        [UNUserNotificationCenter.currentNotificationCenter
            setNotificationCategories:[NSSet setWithArray:m_known.allValues]];
    }

    QMutex m_mutex;
    NSMutableDictionary<NSString *, UNNotificationCategory *> *const m_known =
        [NSMutableDictionary new];
};

// Through the UserNotifications framework, which only works in an app bundle. What macOS answers
// comes later and on threads of its own, so it goes to atomics that outlive this object.
class UserNotifications : public Notifier
{
public:
    UserNotifications()
    {
        m_delegate = [[HighravenNotificationDelegate alloc]
            initWithClicked:[this](const QString &session) { clicked(session); }
            acted:[this](const QString &session, const QString &link) { acted(session, link); }
            dismissed:[this](const QString &name) { dismissed(name); }];
        UNUserNotificationCenter *center = UNUserNotificationCenter.currentNotificationCenter;
        // Now, and not later: a click that started this program is told as soon as the event loop
        // runs.
        center.delegate = m_delegate;
        const auto categories = m_categories;
        [center getNotificationCategoriesWithCompletionHandler:^(
                    NSSet<UNNotificationCategory *> *earlier) {
            categories->add(earlier);
        }];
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

    bool show(const Notice &notice, const NoticeAction &action, const QString &name,
              const QString &sound, QString *) override
    {
        UNMutableNotificationContent *content = [UNMutableNotificationContent new];
        UNNotificationAttachment *shown = attachment(picture(notice));
        if (shown)
            content.attachments = @[ shown ];
        const NoticeLines lines = noticeLines(notice, shown != nil);
        content.title = lines.title.toNSString();
        content.subtitle = lines.subtitle.toNSString();
        content.body = lines.text.toNSString();
        content.sound = systemSound(sound);                       // macOS adds none by itself
        content.threadIdentifier = notice.sessionId.toNSString(); // one stack for each session
        content.categoryIdentifier = m_categories->of(action);
        content.userInfo =
            @{@"session" : notice.sessionId.toNSString(), @"link" : action.link.toNSString()};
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
    const std::shared_ptr<Categories> m_categories = std::make_shared<Categories>();
    const std::shared_ptr<std::atomic<Setting>> m_setting =
        std::make_shared<std::atomic<Setting>>(Setting::Unknown);
};

} // namespace

std::unique_ptr<Notifier> makeNotifier()
{
    return std::make_unique<UserNotifications>();
}

} // namespace highraven
