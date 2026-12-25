#include "collector/Waits.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QString stuckSince(const Session &session)
{
    return u"stuck:"_s + session.id + u'@' + timeToText(session.lastEventAt);
}

} // namespace

QList<Wait> openWaits(const Session &session, const QString &stateEventId)
{
    QList<Wait> waits;
    if (session.state == SessionState::NeedsInput || session.state == SessionState::Error) {
        waits.append({session.state == SessionState::Error ? u"error"_s
                      : session.mayNeedInput()             ? u"may_need_input"_s
                                                           : u"needs_input"_s,
                      stateEventId.isEmpty() ? session.id + u'@' + timeToText(session.stateSince)
                                             : stateEventId,
                      session.stateSince, session.needs && session.needs->canWait});
    }
    if (session.stuck)
        waits.append({u"stuck"_s, stuckSince(session), session.lastEventAt});
    return waits;
}

QString waitForMe(const Session &session, const QString &askEventId)
{
    if (session.state == SessionState::NeedsInput || session.state == SessionState::Error) {
        return askEventId.isEmpty() ? session.id + u'@' + timeToText(session.stateSince)
                                    : askEventId;
    }
    return session.stuck && session.state != SessionState::Ended ? stuckSince(session) : QString();
}

} // namespace highraven
