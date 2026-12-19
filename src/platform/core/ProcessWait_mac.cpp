#include "platform/core/ProcessWait.h"

namespace highraven
{

// kqueue could tell, but whether Qt's event loop of a program with an icon can wait for it is not
// tried. Looking is cheap.
std::unique_ptr<ProcessWait> ProcessWait::of(const ProcessIdentity &)
{
    return nullptr;
}

} // namespace highraven
