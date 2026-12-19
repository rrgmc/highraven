#include "platform/gui/Desktop.h"

#include <QApplication>

namespace highraven::desktop
{

void install() {}

void bringToCurrentDesktop(QWidget * /*window*/) {}

bool isInFront()
{
    return QApplication::activeWindow() != nullptr;
}

void setInDock(bool /*isThere*/) {}

void whenReopened(std::function<void()> /*show*/) {}

bool macLook()
{
    return false;
}

void zoom(QWidget * /*window*/) {}

void bringAllToFront() {}

// Not looked up: the page opens instead.
bool hasProgramFor(const QString & /*scheme*/)
{
    return false;
}

} // namespace highraven::desktop
