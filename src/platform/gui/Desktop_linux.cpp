#include "platform/gui/Desktop.h"

#include <QApplication>

namespace highraven::desktop
{

void install() {}

void bringToCurrentDesktop(QWidget * /*window*/) {}

void followToCurrentSpace(QWidget * /*window*/) {}

bool isInFront()
{
    return QApplication::activeWindow() != nullptr;
}

bool tellsBeforeMinimising()
{
    return false;
}

bool asksToMinimise(const QByteArray & /*eventType*/, const void * /*message*/)
{
    return false;
}

void setInDock(bool /*isThere*/) {}

void setDockCounts(int /*left*/, int /*right*/) {}

void whenReopened(std::function<void()> /*show*/) {}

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
