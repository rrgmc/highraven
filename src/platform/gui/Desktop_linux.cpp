#include "platform/gui/Desktop.h"

#include <QApplication>
#include <QTimer>
#include <QWidget>

namespace highraven::desktop
{

void install() {}

void bringToCurrentDesktop(QWidget * /*window*/) {}

void followToCurrentSpace(QWidget * /*window*/) {}

void changeStaysOnTop(QWidget *window, bool isOnTop)
{
    if (!canStayOnTop())
        return;
    // Later: this hides the window, which may be showing right now.
    QTimer::singleShot(0, window, [window, isOnTop] {
        const bool wasVisible = window->isVisible();
        window->setWindowFlag(Qt::WindowStaysOnTopHint, isOnTop);
        if (wasVisible)
            window->show();
    });
}

bool canStayOnTop()
{
    return !QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
}

bool isInFront()
{
    return QApplication::activeWindow() != nullptr;
}

bool tellsBeforeMinimizing()
{
    return false;
}

bool asksToMinimize(const QByteArray & /*eventType*/, const void * /*message*/)
{
    return false;
}

void setInDock(bool /*isThere*/) {}

void setDockCounts(int /*left*/, int /*right*/) {}

void whenAppHides(QObject * /*context*/, std::function<void(bool isHidden)> /*changed*/) {}

void whenReopened(std::function<void()> /*show*/) {}

// The window manager draws it.
void setTitleBarColor(QWidget * /*window*/, const QColor & /*color*/, const QColor & /*text*/) {}

bool macLook()
{
    return false;
}

void zoom(QWidget * /*window*/) {}

void bringAllToFront() {}

// Not looked up: the page opens instead.
bool systemIsDark()
{
    return false;
}

bool wantsLessMotion()
{
    return false;
}

bool hasProgramFor(const QString & /*scheme*/)
{
    return false;
}

} // namespace highraven::desktop
