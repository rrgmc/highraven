// Copied from src/ui/TrayIcon_mac.mm of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "platform/gui/TrayIcon.h"

#include <QAction>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QMenu>
#include <QPointer>

#import <AppKit/AppKit.h>

// Builds the native menu from the QMenu each time it opens, so it follows the actions' text, ticks
// and enabled state.
@interface HighravenTrayMenuDelegate : NSObject <NSMenuDelegate>
- (instancetype)initWithMenu:(QMenu *)menu;
@end

@implementation HighravenTrayMenuDelegate {
    QPointer<QMenu> _menu;
}

- (instancetype)initWithMenu:(QMenu *)menu
{
    if ((self = [super init]))
        _menu = menu;
    return self;
}

- (void)menuNeedsUpdate:(NSMenu *)nsMenu
{
    if (_menu)
        emit _menu->aboutToShow();
    [nsMenu removeAllItems];
    if (!_menu)
        return;
    const QList<QAction *> actions = _menu->actions();
    for (QAction *action : actions) {
        if (!action->isVisible())
            continue;
        if (action->isSeparator()) {
            [nsMenu addItem:[NSMenuItem separatorItem]];
            continue;
        }
        // "&&" is one "&", and a single one marks a mnemonic, which native menus have not.
        QString title = action->text();
        title.replace(QLatin1String("&&"), QString(QChar(1)));
        title.remove(u'&').replace(QChar(1), u'&');
        NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:title.toNSString()
                                                      action:@selector(itemClicked:)
                                               keyEquivalent:@""];
        item.target = self;
        item.representedObject = [NSValue valueWithPointer:action];
        item.enabled = action->isEnabled();
        item.state = action->isChecked() ? NSControlStateValueOn : NSControlStateValueOff;
        [nsMenu addItem:item];
    }
}

- (void)itemClicked:(NSMenuItem *)item
{
    if (!_menu)
        return;
    // The menu can have changed since it opened, so only an action that is still in it.
    void *clicked = static_cast<NSValue *>(item.representedObject).pointerValue;
    const QList<QAction *> actions = _menu->actions();
    for (QAction *action : actions) {
        // Run it after the menu has finished tracking.
        if (action == clicked)
            QMetaObject::invokeMethod(action, &QAction::trigger, Qt::QueuedConnection);
    }
}

@end

namespace highraven
{

namespace
{

NSImage *toNSImage(const QIcon &icon)
{
    const NSSize size = NSMakeSize(18, 18);
    NSImage *image = [[NSImage alloc] initWithSize:size];
    for (const qreal scale : {1.0, 2.0}) {
        const QImage qimage = icon.pixmap(QSize(18, 18), scale).toImage();
        CGImageRef cgImage = qimage.toCGImage();
        if (!cgImage)
            continue;
        NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithCGImage:cgImage];
        CGImageRelease(cgImage);
        rep.size = size;
        [image addRepresentation:rep];
    }
    [image setTemplate:icon.isMask()]; // "template" is a C++ keyword
    return image;
}

class NativeTrayIcon : public TrayIcon
{
public:
    NativeTrayIcon(const QIcon &icon, QMenu *menu)
    {
        m_delegate = [[HighravenTrayMenuDelegate alloc] initWithMenu:menu];
        m_menu = [[NSMenu alloc] init];
        m_menu.autoenablesItems = NO;
        m_menu.delegate = m_delegate;
        m_item = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
        m_item.button.image = toNSImage(icon);
        m_item.menu = m_menu;
    }
    ~NativeTrayIcon() override { [NSStatusBar.systemStatusBar removeStatusItem:m_item]; }

    void setIcon(const QIcon &icon) override { m_item.button.image = toNSImage(icon); }
    void setToolTip(const QString &text) override { m_item.button.toolTip = text.toNSString(); }

private:
    NSStatusItem *m_item = nil;
    NSMenu *m_menu = nil;
    HighravenTrayMenuDelegate *m_delegate = nil;
};

} // namespace

TrayPlace systemTray()
{
    // The offscreen platform of the tests has no menu bar.
    return {.isAvailable = [] { return QGuiApplication::platformName() == QLatin1String("cocoa"); },
            .show = [](const QIcon &icon, QMenu *menu) -> std::unique_ptr<TrayIcon> {
                return std::make_unique<NativeTrayIcon>(icon, menu);
            },
            .oneColour = true};
}

} // namespace highraven
