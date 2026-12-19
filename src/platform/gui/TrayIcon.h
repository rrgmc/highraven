// Copied from src/ui/TrayIcon.h of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#pragma once

#include <QObject>

#include <functional>
#include <memory>

class QIcon;
class QMenu;

namespace highraven
{

// The icon in the notification area of Windows and Linux, or in the menu bar of macOS. Clicking it
// opens its menu.
//
// On macOS it is a native NSStatusItem. Before Qt 6.12, QSystemTrayIcon aborts on macOS 27 when the
// icon is clicked: it reads the click count of an event that is no longer a mouse event. Elsewhere
// it is a QSystemTrayIcon.
class TrayIcon : public QObject
{
    Q_OBJECT

public:
    virtual void setIcon(const QIcon &icon) = 0;
    virtual void setToolTip(const QString &text) = 0;

signals:
    // A left click. Not on macOS, where any click opens the menu.
    void triggered();
};

// Where the icon goes. Behind functions, so that a test has a place of its own.
struct TrayPlace {
    // Not yet while the taskbar starts, and never on a desktop without one.
    std::function<bool()> isAvailable;
    // Shows an icon with this menu, until the object goes. The menu says aboutToShow() each time it
    // opens, and is then read again.
    std::function<std::unique_ptr<TrayIcon>(const QIcon &icon, QMenu *menu)> show;
    // The icon is one colour that the system chooses (a template image), so it has no other.
    bool oneColour = false;
};
TrayPlace systemTray();

} // namespace highraven
