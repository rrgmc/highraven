#pragma once

#include <QList>

class QAction;
class QMainWindow;

namespace highraven
{

// What the menu bar of a window has on macOS only, where it is the menu bar of the whole app and
// the system takes no key for a window by itself. Elsewhere these do nothing.

// The Window menu: Minimize (Cmd+M), Zoom and Bring All to Front. Added after the menus that are
// there.
void addMacWindowMenu(QMainWindow *window);

// For a window without menus of its own: File with `close` and the app's own actions, and Window.
void addMacMenus(QMainWindow *window, QAction *close, const QList<QAction *> &appActions);

} // namespace highraven
