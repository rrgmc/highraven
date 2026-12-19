#include "notify.h"

#import <AppKit/AppKit.h>
#import <UserNotifications/UserNotifications.h>

@interface M0Delegate : NSObject <UNUserNotificationCenterDelegate>
@property(nonatomic) Notifier *owner;
@end
@implementation M0Delegate
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
       willPresentNotification:(UNNotification *)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))done {
    done(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList);
}
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
    didReceiveNotificationResponse:(UNNotificationResponse *)response
             withCompletionHandler:(void (^)(void))done {
    const QString session = QString::fromNSString(response.notification.request.content.userInfo[@"session"]);
    dispatch_async(dispatch_get_main_queue(), ^{ self.owner->clicked(session); });
    done();
}
@end

namespace {
class MacNotifier : public Notifier {
    M0Delegate *delegate_ = [M0Delegate new];
    QString status_ = "not asked yet";

public:
    MacNotifier() {
        delegate_.owner = this;
        UNUserNotificationCenter *c = [UNUserNotificationCenter currentNotificationCenter];
        c.delegate = delegate_;
        [c requestAuthorizationWithOptions:UNAuthorizationOptionAlert | UNAuthorizationOptionSound
                         completionHandler:^(BOOL granted, NSError *error) {
                             const QString s = granted ? "on" : "refused: " + QString::fromNSString(error.localizedDescription ?: @"by the user");
                             dispatch_async(dispatch_get_main_queue(), ^{ status_ = s; log("authorization: " + s); });
                         }];
    }
    void show(const QString &session, const QString &title, const QString &body) override {
        UNMutableNotificationContent *n = [UNMutableNotificationContent new];
        n.title = title.toNSString();
        n.body = body.toNSString();
        n.userInfo = @{@"session" : session.toNSString()};
        const QString id = session; // a block keeps a reference as a reference, and it runs after the caller's string is gone
        UNNotificationRequest *r = [UNNotificationRequest requestWithIdentifier:session.toNSString() content:n trigger:nil];
        [[UNUserNotificationCenter currentNotificationCenter]
            addNotificationRequest:r
             withCompletionHandler:^(NSError *error) {
                 const QString s = error ? "failed: " + QString::fromNSString(error.localizedDescription) : QString("handed over");
                 dispatch_async(dispatch_get_main_queue(), ^{ log("notice " + id + " " + s); });
             }];
    }
    QString status() override { return status_; }
};
} // namespace

std::unique_ptr<Notifier> makeNotifier() { return std::make_unique<MacNotifier>(); }
void allowForeground(qint64) {}
void makeAccessoryApp() {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    [NSApp finishLaunching];
}
