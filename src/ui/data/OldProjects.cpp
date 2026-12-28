#include "ui/data/OldProjects.h"

namespace highraven
{

using namespace Qt::StringLiterals;

QSet<QString> oldProjects(const QHash<QString, SessionPointer> &sessions, const PillLooks &looks,
                          Time now)
{
    QSet<QString> old;
    QSet<QString> inUse{QString()};
    for (const SessionPointer &known : sessions) {
        const Session &session = known->session;
        if (session.archived && now - session.lastEventAt >= kProjectIsOldAfter)
            old.insert(session.project);
        else
            inUse.insert(session.project);
    }
    old.subtract(inUse);
    old.removeIf(
        [&looks](const QString &project) { return !looks.of(u"project"_s, project).isPlain(); });
    return old;
}

} // namespace highraven
