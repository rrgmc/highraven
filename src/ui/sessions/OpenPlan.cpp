#include "ui/sessions/OpenPlan.h"

#include "protocol/Session.h"
#include "ui/data/LinkTemplates.h"

namespace highraven
{

OpenPlan OpenPlan::of(const Session &session, const QString &machine,
                      const LinkTemplates &templates,
                      const std::function<bool(const QString &scheme)> &hasProgram)
{
    const OpenLinks &open = session.open;
    const bool isHere = !machine.isEmpty() && session.machine == machine;
    const QString app = isHere && !open.local.isEmpty() ? open.local : open.app;
    const bool hasTerminal = isHere && open.terminal && session.state != SessionState::Ended;
    if (!app.isEmpty()) {
        for (const QString &link : {templates.applied(session.accountId, app), app}) {
            if (!link.isEmpty() && hasProgram(link.section(u':', 0, 0)))
                return {link, open.web, hasTerminal};
        }
    }
    return {open.web, {}, hasTerminal};
}

} // namespace highraven
