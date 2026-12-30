// Copied from src/ui/Desktop.cpp of rrapps, the author's own and not public, and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/rrapps.txt
#include "platform/gui/Desktop.h"

#include <QVariant>
#include <QWidget>

#include <algorithm>

namespace highraven::desktop
{

namespace
{

constexpr char onTopProperty[] = "highraven_staysOnTop";

} // namespace

void setStaysOnTop(QWidget *window, bool isOnTop)
{
    if (staysOnTop(window) == isOnTop)
        return;
    window->setProperty(onTopProperty, isOnTop);
    changeStaysOnTop(window, isOnTop);
}

void renew(QWidget *window)
{
    if (staysOnTop(window))
        changeStaysOnTop(window, true);
}

bool staysOnTop(const QWidget *window)
{
    return window->property(onTopProperty).toBool();
}

void showInFront(QWidget *window)
{
    if (window->isMinimized())
        window->setWindowState(window->windowState() & ~Qt::WindowMinimized);
    // First, as a hidden window would show on the Space that it was on.
    followToCurrentSpace(window);
    window->show();
    bringToCurrentDesktop(window);
    window->raise();
    window->activateWindow();
}

QPoint centeredOnWindow(const QRect &window, const QSize &size, const QMargins &frame,
                        const QRect &available)
{
    const int width = size.width() + frame.left() + frame.right();
    const int height = size.height() + frame.top() + frame.bottom();
    const QPoint center = window.center();
    int x = center.x() - width / 2;
    int y = center.y() - height / 2;
    // The far edges first, so a dialog larger than the screen keeps its title bar and its
    // top-left corner on it.
    x = std::max(std::min(x, available.x() + available.width() - width), available.x());
    y = std::max(std::min(y, available.y() + available.height() - height), available.y());
    return {x, y};
}

} // namespace highraven::desktop
