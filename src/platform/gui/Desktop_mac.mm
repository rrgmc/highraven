// Copied from src/ui/Desktop_mac.mm of rrapps, the author's own and not public, and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/rrapps.txt
#include "platform/gui/Desktop.h"

#import <AppKit/AppKit.h>
#import <objc/runtime.h>

#include <QApplication>
#include <QColor>
#include <QDialog>
#include <QEvent>
#include <QPointer>
#include <QTimer>
#include <QWidget>

// From src/platform/TrayMac.mm of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
@interface HighravenReopenHandler : NSObject
- (instancetype)initWithCallback:(std::function<void()>)callback;
@end

@implementation HighravenReopenHandler {
    std::function<void()> _callback;
}

- (instancetype)initWithCallback:(std::function<void()>)callback
{
    if ((self = [super init]))
        _callback = std::move(callback);
    return self;
}

- (void)handleReopen:(NSAppleEventDescriptor *)event withReplyEvent:(NSAppleEventDescriptor *)reply
{
    Q_UNUSED(event);
    Q_UNUSED(reply);
    _callback();
}

@end

// Keeps the level of the windows that stay on top. Qt sets the usual one again whenever it sets a
// window's flags, which it also does after a layout of the toolbars (docs/platforms.md, "macOS: a
// window that stays on top"). So this follows the level itself, whatever changes it.
@interface HighravenLevelKeeper : NSObject
- (void)keep:(NSWindow *)window;
- (void)letGo:(NSWindow *)window;
@end

@implementation HighravenLevelKeeper {
    NSHashTable<NSWindow *> *_windows; // weak, so closed ones drop out
}

- (instancetype)init
{
    if ((self = [super init]))
        _windows = [NSHashTable weakObjectsHashTable];
    return self;
}

- (void)keep:(NSWindow *)window
{
    if (![_windows containsObject:window]) {
        [_windows addObject:window];
        [window addObserver:self forKeyPath:@"level" options:0 context:nil];
    }
    window.level = NSFloatingWindowLevel;
}

- (void)letGo:(NSWindow *)window
{
    if ([_windows containsObject:window]) {
        [window removeObserver:self forKeyPath:@"level"];
        [_windows removeObject:window];
    }
    window.level = NSNormalWindowLevel;
}

- (void)observeValueForKeyPath:(NSString *)path
                      ofObject:(id)object
                        change:(NSDictionary<NSKeyValueChangeKey, id> *)change
                       context:(void *)context
{
    Q_UNUSED(path);
    Q_UNUSED(change);
    Q_UNUSED(context);
    NSWindow *window = object;
    // A higher level is that of a modal dialog, which lower() sees to. In full screen the level is
    // the system's, and keepOnTop() sets it afterwards.
    if (window.level < NSFloatingWindowLevel && !(window.styleMask & NSWindowStyleMaskFullScreen))
        window.level = NSFloatingWindowLevel;
}

@end

namespace
{

// One of the numbers on the Dock icon, as the system's own badge looks. `icon` has 128 points.
void drawCount(int count, NSColor *color, bool atLeft, NSRect icon)
{
    if (count <= 0)
        return;
    constexpr CGFloat height = 46;
    constexpr CGFloat most = 62; // the other number has the other half
    constexpr CGFloat padding = 9;
    NSString *text = count > 99 ? @"99+" : [NSString stringWithFormat:@"%d", count];
    CGFloat fontSize = 30;
    const auto attributes = [&fontSize] {
        return @{
            NSFontAttributeName : [NSFont systemFontOfSize:fontSize weight:NSFontWeightMedium],
            NSForegroundColorAttributeName : NSColor.whiteColor
        };
    };
    NSSize size = [text sizeWithAttributes:attributes()];
    if (size.width > most - 2 * padding) {
        fontSize *= (most - 2 * padding) / size.width;
        size = [text sizeWithAttributes:attributes()];
    }
    const CGFloat width = qBound(height, size.width + 2 * padding, most);
    const NSRect badge = NSMakeRect(atLeft ? NSMinX(icon) : NSMaxX(icon) - width,
                                    NSMaxY(icon) - height, width, height);
    [color setFill];
    [[NSBezierPath bezierPathWithRoundedRect:badge xRadius:height / 2 yRadius:height / 2] fill];
    [text drawAtPoint:NSMakePoint(NSMidX(badge) - size.width / 2, NSMidY(badge) - size.height / 2)
        withAttributes:attributes()];
}

} // namespace

// The app's icon with the numbers of setDockCounts(), for the Dock, which scales it.
@interface HighravenDockIcon : NSView
@property(nonatomic) int left;
@property(nonatomic) int right;
@end

@implementation HighravenDockIcon

- (void)drawRect:(NSRect)dirty
{
    Q_UNUSED(dirty);
    [NSApp.applicationIconImage drawInRect:self.bounds];
    drawCount(self.left, NSColor.systemBlueColor, true, self.bounds);
    drawCount(self.right, NSColor.systemRedColor, false, self.bounds);
}

@end

namespace
{

// What setInDock() was asked for last.
bool isWantedInDock = true;

// What setDockCounts() was asked for last.
int leftCount = 0;
int rightCount = 0;

// Not with the tile's badgeLabel: macOS hides that of an app that may show notifications but did
// not ask for badges too (docs/platforms.md, "macOS: numbers on the Dock icon").
void applyDockCounts()
{
    NSDockTile *tile = NSApp.dockTile;
    if (leftCount > 0 || rightCount > 0) {
        auto *icon = [[HighravenDockIcon alloc] initWithFrame:NSMakeRect(0, 0, 128, 128)];
        icon.left = leftCount;
        icon.right = rightCount;
        tile.contentView = icon;
    } else {
        tile.contentView = nil; // the system draws the icon again
    }
    [tile display];
}

void applyDock()
{
    const NSApplicationActivationPolicy policy = isWantedInDock
                                                     ? NSApplicationActivationPolicyRegular
                                                     : NSApplicationActivationPolicyAccessory;
    if (NSApp.activationPolicy == policy)
        return;
    [NSApp setActivationPolicy:policy];
    // The icon that comes back is a new one.
    if (isWantedInDock)
        applyDockCounts();
}

// The native windows of the modal dialogs on screen; weak, so closed ones drop out.
NSHashTable<NSWindow *> *dialogWindows()
{
    static NSHashTable<NSWindow *> *windows = [NSHashTable weakObjectsHashTable];
    return windows;
}

// The NSWindow of a widget's window, or nil when it has none yet. Never creates one: a native
// file dialog keeps its QFileDialog without a window of its own.
NSWindow *nativeWindow(QWidget *widget)
{
    // The offscreen platform of the tests has no NSView behind winId().
    if (QGuiApplication::platformName() != QLatin1String("cocoa"))
        return nil;
    QWidget *top = widget ? widget->window() : nullptr;
    if (!top || !top->windowHandle())
        return nil;
    // A bridged cast: ARC refuses to turn an integer into an object pointer directly.
    auto *view = (__bridge NSView *)reinterpret_cast<void *>(top->winId());
    return view ? view.window : nil;
}

// AppKit puts the window of a modal session at the modal panel level, above every other app's
// windows, including the Screenshot controls. It belongs at the level of its owner, which is a
// higher one while that stays on top (setStaysOnTop()).
void lower(NSWindow *window)
{
    if (window.visible && window.level == NSModalPanelWindowLevel)
        window.level = window.parentWindow ? window.parentWindow.level : NSNormalWindowLevel;
}

void attach(QDialog *dialog)
{
    NSWindow *window = nativeWindow(dialog);
    if (!window)
        return;
    [dialogWindows() addObject:window];
    // As a child window it stays directly above its owner and comes forward with it, without
    // the raised level. A dialog of a dialog attaches to that dialog.
    QWidget *owner = dialog->parentWidget() ? dialog->parentWidget()->window() : nullptr;
    NSWindow *ownerWindow = owner && owner->isVisible() ? nativeWindow(owner) : nil;
    if (ownerWindow && ownerWindow != window && window.parentWindow != ownerWindow)
        [ownerWindow addChildWindow:window ordered:NSWindowAbove];
    lower(window);
}

void detach(QDialog *dialog)
{
    NSWindow *window = nativeWindow(dialog);
    if (!window)
        return;
    if (window.parentWindow)
        [window.parentWindow removeChildWindow:window];
    [dialogWindows() removeObject:window];
}

HighravenLevelKeeper *levelKeeper()
{
    static HighravenLevelKeeper *keeper = [[HighravenLevelKeeper alloc] init];
    return keeper;
}

// Sets the level of each window that belongs on top again, once the system is done with what it
// does: after full screen, and when a window shows, which can have a new native one then.
void keepOnTop()
{
    dispatch_async(dispatch_get_main_queue(), ^{
        const QWidgetList all = QApplication::topLevelWidgets();
        for (QWidget *window : all) {
            if (window->isVisible() && !window->isFullScreen() &&
                highraven::desktop::staysOnTop(window))
                highraven::desktop::changeStaysOnTop(window, true);
        }
    });
}

class ShowFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Show) {
            auto *window = qobject_cast<QWidget *>(watched);
            if (window && window->isWindow() && highraven::desktop::staysOnTop(window))
                keepOnTop();
        }
        return false;
    }
};

// Attaches each modal dialog once its native window is on screen, and detaches it when it
// hides. Qt makes the native window while showing, so the attachment waits for the event loop.
class DialogFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *dialog = qobject_cast<QDialog *>(watched);
        if (!dialog || !dialog->isWindow())
            return QObject::eventFilter(watched, event);
        if (event->type() == QEvent::Show) {
            // exec() marks a dialog modal with WA_ShowModal before it sets the modality. A
            // native dialog, such as the folder picker, shows instead of its QDialog.
            const bool modal =
                dialog->windowModality() != Qt::NonModal || dialog->testAttribute(Qt::WA_ShowModal);
            if (modal && !dialog->testAttribute(Qt::WA_DontShowOnScreen)) {
                QPointer<QDialog> child(dialog);
                QTimer::singleShot(0, this, [child] {
                    if (child && child->isVisible())
                        attach(child);
                });
            }
        } else if (event->type() == QEvent::Hide) {
            detach(dialog);
        }
        return QObject::eventFilter(watched, event);
    }
};

} // namespace

namespace highraven::desktop
{

void followToCurrentSpace(QWidget *window)
{
    NSWindow *native = nativeWindow(window);
    if (!native)
        return;
    // AppKit moves a window that is on another Space when it is activated next.
    native.collectionBehavior |= NSWindowCollectionBehaviorMoveToActiveSpace;
    // The app becomes active only later, so the flag stays a while. Left on the window, it would
    // move it at a click on the Dock icon too (docs/platforms.md, "From the Qt 6 guide").
    // Only the latest call takes it away.
    static char latestKey;
    NSObject *call = [[NSObject alloc] init];
    objc_setAssociatedObject(native, &latestKey, call, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    __weak NSWindow *weakWindow = native;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        NSWindow *later = weakWindow;
        if (later && objc_getAssociatedObject(later, &latestKey) == call)
            later.collectionBehavior &= ~NSWindowCollectionBehaviorMoveToActiveSpace;
    });
}

void bringToCurrentDesktop(QWidget *window)
{
    // Qt never puts such a window on the screen, but ordering its NSWindow to the front would.
    if (window->testAttribute(Qt::WA_DontShowOnScreen))
        return;
    NSWindow *native = nativeWindow(window);
    if (!native)
        return;
    followToCurrentSpace(window);
    // Qt activates the app only when it raises a window that is on screen. One that comes out of
    // the Dock is not there yet, and would open behind the other apps.
    [NSApp activateIgnoringOtherApps:YES];
    [native makeKeyAndOrderFront:nil];
}

void changeStaysOnTop(QWidget *window, bool isOnTop)
{
    // Not with Qt::WindowStaysOnTopHint: Qt puts such a window at the level of modal panels, above
    // the Screenshot controls too.
    NSWindow *native = nativeWindow(window);
    if (!native)
        return;
    if (isOnTop)
        [levelKeeper() keep:native];
    else
        [levelKeeper() letGo:native];
}

bool canStayOnTop()
{
    return true;
}

bool isInFront()
{
    return QApplication::activeWindow() != nullptr;
}

void setInDock(bool isThere)
{
    // The offscreen platform of the tests has no Dock.
    if (QGuiApplication::platformName() != QLatin1String("cocoa"))
        return;
    isWantedInDock = isThere;
    if (isThere) {
        applyDock();
        return;
    }
    // Later: on macOS 27 the icon stays when the app leaves the Dock while AppKit still handles the
    // click on the window's close button.
    dispatch_async(dispatch_get_main_queue(), ^{
        applyDock();
    });
}

void setDockCounts(int left, int right)
{
    // The offscreen platform of the tests has no Dock.
    if (QGuiApplication::platformName() != QLatin1String("cocoa"))
        return;
    leftCount = left;
    rightCount = right;
    applyDockCounts();
}

void whenAppHides(QObject *context, std::function<void(bool isHidden)> changed)
{
    NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
    const auto follow = [&](NSNotificationName name, bool isHidden) {
        // Its own copy: a block keeps what is captured here by reference as a reference.
        const std::function<void(bool)> tell = changed;
        const id observer = [center addObserverForName:name
                                                object:nil
                                                 queue:nil
                                            usingBlock:^(NSNotification *) {
                                                tell(isHidden);
                                            }];
        QObject::connect(context, &QObject::destroyed, [observer] {
            [NSNotificationCenter.defaultCenter removeObserver:observer];
        });
    };
    follow(NSApplicationDidHideNotification, true);
    follow(NSApplicationDidUnhideNotification, false);
}

void whenReopened(std::function<void()> show)
{
    static HighravenReopenHandler *handler = nil;
    handler = [[HighravenReopenHandler alloc] initWithCallback:std::move(show)];
    const auto take = [] {
        [NSAppleEventManager.sharedAppleEventManager setEventHandler:handler
                                                         andSelector:@selector(handleReopen:
                                                                             withReplyEvent:)
                                                       forEventClass:kCoreEventClass
                                                          andEventID:kAEReopenApplication];
    };
    // AppKit sets a handler of its own while the app starts, so this one comes after it. Anything
    // that looked at the events before, such as a message box, has ended that start already.
    if (NSRunningApplication.currentApplication.finishedLaunching) {
        take();
        return;
    }
    __block id observer = [NSNotificationCenter.defaultCenter
        addObserverForName:NSApplicationDidFinishLaunchingNotification
                    object:nil
                     queue:nil
                usingBlock:^(NSNotification *) {
                    [NSNotificationCenter.defaultCenter removeObserver:observer];
                    take();
                }];
}

void setTitleBarColor(QWidget *window, const QColor &color, const QColor &text)
{
    NSWindow *native = window->testAttribute(Qt::WA_WState_Created) ? nativeWindow(window) : nil;
    if (!native)
        return;
    const bool hasColor = color.isValid();
    // What the window had, to give it back: Qt sets both for a unified toolbar.
    static const char plainKey = 0;
    NSDictionary *plain = objc_getAssociatedObject(native, &plainKey);
    if (hasColor) {
        if (!plain) {
            objc_setAssociatedObject(
                native, &plainKey, @{
                    @"transparent" : @(native.titlebarAppearsTransparent),
                    @"background" : native.backgroundColor
                },
                OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        }
        // A see-through title bar shows the window's background, which the content covers
        // elsewhere.
        native.titlebarAppearsTransparent = YES;
        native.backgroundColor = [NSColor colorWithSRGBRed:color.redF()
                                                     green:color.greenF()
                                                      blue:color.blueF()
                                                     alpha:1];
    } else if (plain) {
        native.titlebarAppearsTransparent = [plain[@"transparent"] boolValue];
        native.backgroundColor = plain[@"background"];
        objc_setAssociatedObject(native, &plainKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    // The title's color follows the appearance. Only the title bar gets one: the window's would
    // reach the controls that Qt draws.
    NSView *titleBar = [native standardWindowButton:NSWindowCloseButton].superview;
    titleBar.appearance =
        hasColor ? [NSAppearance appearanceNamed:text.lightnessF() > 0.5F ? NSAppearanceNameDarkAqua
                                                                          : NSAppearanceNameAqua]
                 : nil;
}

bool macLook()
{
    return true;
}

bool tellsBeforeMinimizing()
{
    return false;
}

bool asksToMinimize(const QByteArray & /*eventType*/, const void * /*message*/)
{
    return false;
}

void zoom(QWidget *window)
{
    [nativeWindow(window) performZoom:nil];
}

void bringAllToFront()
{
    [NSApp arrangeInFront:nil];
}

bool wantsLessMotion()
{
    return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
}

bool hasProgramFor(const QString &scheme)
{
    NSURL *url = [NSURL URLWithString:(scheme + QLatin1String(":")).toNSString()];
    return url && [NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:url] != nil;
}

void install()
{
    qApp->installEventFilter(new DialogFilter(qApp));
    qApp->installEventFilter(new ShowFilter(qApp));
    [NSNotificationCenter.defaultCenter addObserverForName:NSWindowDidExitFullScreenNotification
                                                    object:nil
                                                     queue:nil
                                                usingBlock:^(NSNotification *) {
                                                    keepOnTop();
                                                }];
    // AppKit raises the window of a modal session again when the session starts and when the
    // app activates or deactivates, so lower the dialogs after each of those.
    for (NSNotificationName name in @[
             NSApplicationDidBecomeActiveNotification, NSApplicationDidResignActiveNotification,
             NSWindowDidBecomeKeyNotification
         ]) {
        [NSNotificationCenter.defaultCenter
            addObserverForName:name
                        object:nil
                         queue:nil
                    usingBlock:^(NSNotification *) {
                        for (NSWindow *w in dialogWindows().allObjects)
                            lower(w);
                    }];
    }
}

} // namespace highraven::desktop
