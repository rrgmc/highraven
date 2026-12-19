#include "platform/gui/Desktop.h"

namespace highraven::desktop
{

void install() {}

void bringToCurrentDesktop(QWidget * /*window*/) {}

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
