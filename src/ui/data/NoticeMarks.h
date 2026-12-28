#pragma once

#include "protocol/Notice.h"

#include <QList>
#include <QSet>
#include <QString>

#include <chrono>

namespace highraven
{

struct Session;

// Which sessions sent a notification a short while ago, for the bell in their lines
// (docs/design.md, "A session's line"). It goes by what the collector sent, whichever computer or
// phone showed it.
class NoticeMarks
{
public:
    // Long enough to look up which session a notification was from.
    static constexpr std::chrono::minutes kShown{5};

    // Each says whether anything changed.
    bool add(const Notice &notice, Time now);
    // The user acted on them, on any device (docs/collector.md, "Handled on one device").
    bool remove(const QList<qint64> &notices);
    // Takes away what is over, by the session: null for one that is hidden or gone. It is as new as
    // the notice `upToNotice`, so it says nothing of a later one.
    bool look(const QString &id, const Session *session, qint64 upToNotice);

    // Those that may have a mark.
    QSet<QString> sessions() const;
    // The newest that still counts, or null.
    const Notice *of(const QString &session, Time now) const;

private:
    struct Mark {
        Notice notice;
        bool wasTrue = false; // as isMatterOver() has it
    };
    QList<Mark> m_marks; // by their IDs
    // Those that are over. The collector tells again of the last hour when all is loaded again, and
    // an answer can be older than what the stream said.
    QSet<qint64> m_over;
};

} // namespace highraven
