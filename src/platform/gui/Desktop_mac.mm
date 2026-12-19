// Copied from src/ui/Desktop_mac.mm of rrapps (https://github.com/rrgmc/rrapps), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/rrapps.txt
#include "platform/gui/Desktop.h"

#import <AppKit/AppKit.h>

#include <QApplication>
#include <QDialog>
#include <QEvent>
#include <QPointer>
#include <QTimer>
#include <QWidget>

namespace
{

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
// windows, including the Screenshot controls.
void lower(NSWindow *window)
{
    if (window.visible && window.level == NSModalPanelWindowLevel)
        window.level = NSNormalWindowLevel;
}

void attach(QDialog *dialog)
{
    NSWindow *window = nativeWindow(dialog);
    if (!window)
        return;
    [dialogWindows() addObject:window];
    lower(window);
    // As a child window it stays directly above its owner and comes forward with it, without
    // the raised level. A dialog of a dialog attaches to that dialog.
    QWidget *owner = dialog->parentWidget() ? dialog->parentWidget()->window() : nullptr;
    NSWindow *ownerWindow = owner && owner->isVisible() ? nativeWindow(owner) : nil;
    if (ownerWindow && ownerWindow != window && window.parentWindow != ownerWindow)
        [ownerWindow addChildWindow:window ordered:NSWindowAbove];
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

void bringToCurrentDesktop(QWidget *window)
{
    // AppKit moves a window that is on another Space when it is activated next.
    NSWindow *native = nativeWindow(window);
    if (!native)
        return;
    native.collectionBehavior |= NSWindowCollectionBehaviorMoveToActiveSpace;
    // Qt activates the app only when it raises a window that is on screen. One that comes out of
    // the Dock is not there yet, and would open behind the other apps.
    [NSApp activateIgnoringOtherApps:YES];
    [native makeKeyAndOrderFront:nil];
}

bool macLook()
{
    return true;
}

void zoom(QWidget *window)
{
    [nativeWindow(window) performZoom:nil];
}

void bringAllToFront()
{
    [NSApp arrangeInFront:nil];
}

bool hasProgramFor(const QString &scheme)
{
    NSURL *url = [NSURL URLWithString:(scheme + QLatin1String(":")).toNSString()];
    return url && [NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:url] != nil;
}

void install()
{
    qApp->installEventFilter(new DialogFilter(qApp));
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
