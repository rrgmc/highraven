#include "support/VirtualTime.h"

#include <private/qeventdispatcher_win_p.h>

namespace highraven::testing
{

std::unique_ptr<QAbstractEventDispatcher> systemDispatcher()
{
    return std::make_unique<QEventDispatcherWin32>();
}

} // namespace highraven::testing
