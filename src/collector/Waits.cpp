#include "collector/Waits.h"

namespace highraven
{

using namespace Qt::StringLiterals;

QList<Wait> openWaits(const Session &session, const QString &stateEventId)
{
    QList<Wait> waits;
    const auto since = [&session](Time time) { return session.id + u'@' + timeToText(time); };
    if (session.state == SessionState::NeedsInput || session.state == SessionState::Error) {
        waits.append({session.state == SessionState::Error ? u"error"_s
                      : session.mayNeedInput()             ? u"may_need_input"_s
                                                           : u"needs_input"_s,
                      stateEventId.isEmpty() ? since(session.stateSince) : stateEventId,
                      session.stateSince});
    }
    if (session.stuck)
        waits.append({u"stuck"_s, u"stuck:"_s + since(session.lastEventAt), session.lastEventAt});
    return waits;
}

} // namespace highraven
