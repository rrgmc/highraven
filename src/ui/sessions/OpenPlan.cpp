#include "ui/sessions/OpenPlan.h"

#include "protocol/Session.h"

namespace highraven
{

OpenPlan OpenPlan::of(const Session &session, const QString &machine,
                      const std::function<bool(const QString &scheme)> &hasProgram)
{
    const OpenLinks &open = session.open;
    const bool isHere = !machine.isEmpty() && session.machine == machine;
    const QString app = isHere && !open.local.isEmpty() ? open.local : open.app;
    const bool hasTerminal = isHere && open.terminal && session.state != SessionState::Ended;
    if (!app.isEmpty() && hasProgram(app.section(u':', 0, 0)))
        return {app, open.web, hasTerminal};
    return {open.web, {}, hasTerminal};
}

} // namespace highraven
