// Copied from src/ui/Desktop.h of rrapps, the author's own and not public, and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/rrapps.txt
#pragma once

#include <QByteArray>
#include <QColor>
#include <QMargins>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>

#include <functional>

class QWidget;

// What a window needs from the desktop it is on, beyond what Qt does. One file per system.
namespace highraven::desktop
{

// Once, after the QApplication exists. Windows: a dialog opens on the virtual desktop and the
// monitor of its window, not on stale ones. macOS: a modal dialog is attached to its window at the
// normal level, instead of floating above every other app.
void install();

// Shows `window` to the user: out of the taskbar or the Dock when it is minimized, on the virtual
// desktop or Space that they look at, in front, and with the keyboard. Windows lets only some
// programs take the keyboard: one that was asked to by the program in front must be allowed by it
// first (allowForeground() in platform/channel/Foreground.h).
void showInFront(QWidget *window);

// Moves a window that is shown to the virtual desktop (Windows) or Space (macOS) that the user
// looks at, and on macOS makes it the active one, without which it would not move. showInFront()
// does this.
void bringToCurrentDesktop(QWidget *window);

// macOS: from now on, activating the app moves the window, once it was shown, to the Space that the
// user looks at, instead of taking the user to the window's Space. A click on the Dock icon does
// this too. bringToCurrentDesktop() does it as well, so a window that calls this first acts the
// same before and after. Elsewhere nothing.
void followToCurrentSpace(QWidget *window);

// Keeps a window above those of the other programs, or lets it go under them again. It is not
// hidden for that, as it would be by a change of its Qt::WindowFlags on Windows and macOS. For a
// window that has its native one: from its Show event on.
void setStaysOnTop(QWidget *window, bool isOnTop);
// Its part for each system, which only it calls.
void changeStaysOnTop(QWidget *window, bool isOnTop);
// What setStaysOnTop() was asked for last.
bool staysOnTop(const QWidget *window);
// Whether this desktop lets a program do that. Wayland does not.
bool canStayOnTop();

// Whether the user works in a window of this program. Windows is asked itself: Qt can be late to
// notice that another program took over.
bool isInFront();

// Whether a window hears that the user minimizes it before it is (asksToMinimize()), and not only
// afterwards, as a change of its state.
bool tellsBeforeMinimizing();

// For QWidget::nativeEvent(): whether the message is the user's command to minimize the window,
// which has not happened yet. Windows only, where a window that is to hide must do it now: hidden
// while the system still draws it shrinking, it can leave that picture on the screen, above all
// windows. Minimizing all windows at once (Win+D, Win+M) gives no such command.
bool asksToMinimize(const QByteArray &eventType, const void *message);

// macOS: whether the app has an icon in the Dock and a menu bar. Without them it is like an app
// that lives in the menu bar, for while all of its windows are hidden. Elsewhere nothing.
void setInDock(bool isThere);

// macOS: a number at each upper corner of the app's icon in the Dock, blue at the left and red at
// the right; none for 0. Elsewhere nothing.
void setDockCounts(int left, int right);

// After Qt made the system's window of `window` anew (QEvent::WinIdChange): sets again what the
// functions here had set on the old one.
void renew(QWidget *window);

// macOS: calls `changed` when the user hides the app, as with Cmd+H, and when it comes back, until
// `context` is gone. Qt does not tell it (docs/platforms.md). Elsewhere there is no such thing.
void whenAppHides(QObject *context, std::function<void(bool isHidden)> changed);

// macOS: calls `show` when the app is opened again while it runs, from the Finder or the Dock. No
// second process starts there that could ask for the window. Once, before the event loop starts.
void whenReopened(std::function<void()> show);

// Paints the title bar of a window that is shown in `color`, with its title in `text`, or gives it
// back to the system without a color. Windows 11 and macOS; elsewhere nothing. The system forgets
// it with the window, so call it again after a Show event and after QEvent::WinIdChange.
void setTitleBarColor(QWidget *window, const QColor &color, const QColor &text);

// Whether windows follow the macOS conventions: one toolbar with the title bar, and one menu bar
// for the app.
bool macLook();

// What the Window menu of macOS asks for: the green button of a window, and all of the app's
// windows above those of the others. Elsewhere they do nothing.
void zoom(QWidget *window);
void bringAllToFront();

// Windows: whether the system's own parts, the taskbar and the notifications, are dark. The user
// chooses that apart from the mode of the apps. Elsewhere false. From any thread.
bool systemIsDark();

// Whether the user asked the system for less motion: "Reduce motion" on macOS, "Animation effects"
// turned off on Windows. Not looked up on Linux, where it is false.
bool wantsLessMotion();

// Whether a program is installed that opens links of `scheme`, such as "claude". Opening one
// without it would ask the user to look for an app, or do nothing.
bool hasProgramFor(const QString &scheme);

// The top-left corner of a dialog's frame, centered on its window's frame and kept inside
// `available`, the free area of the screen that holds the window. `size` is the dialog without
// its frame, `frame` the frame's width on each side. A dialog larger than `available` keeps its
// top-left corner inside.
QPoint centeredOnWindow(const QRect &window, const QSize &size, const QMargins &frame,
                        const QRect &available);

} // namespace highraven::desktop
