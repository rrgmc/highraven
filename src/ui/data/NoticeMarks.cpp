#include "ui/data/NoticeMarks.h"

#include "protocol/NoticeMatter.h"

#include <algorithm>
#include <ranges>

namespace highraven
{

bool NoticeMarks::add(const Notice &notice, Time now)
{
    const auto isOld = [now](const Notice &one) { return now - one.time >= kShown; };
    m_marks.removeIf([&](const Mark &mark) { return isOld(mark.notice); });
    if (notice.sessionId.isEmpty() || isOld(notice) || m_over.contains(notice.id))
        return false;
    const auto isAboutSame = [&notice](const Mark &mark) {
        return mark.notice.sessionId == notice.sessionId &&
               isSameMatter(mark.notice.kind, notice.kind);
    };
    // Known already, or older than what is known.
    if (std::ranges::any_of(m_marks, [&](const Mark &mark) {
            return isAboutSame(mark) && mark.notice.id >= notice.id;
        }))
        return false;
    m_marks.removeIf(isAboutSame);
    const auto next = std::ranges::upper_bound(m_marks, notice.id, {},
                                               [](const Mark &mark) { return mark.notice.id; });
    m_marks.insert(next, Mark{notice});
    return true;
}

bool NoticeMarks::remove(const QList<qint64> &notices)
{
    m_over.unite(QSet<qint64>(notices.begin(), notices.end()));
    const auto isOver = [this](const Mark &mark) { return m_over.contains(mark.notice.id); };
    return m_marks.removeIf(isOver) > 0;
}

bool NoticeMarks::look(const QString &id, const Session *session, qint64 upToNotice)
{
    QList<qint64> over;
    for (Mark &mark : m_marks) {
        if (mark.notice.sessionId == id && mark.notice.id <= upToNotice &&
            isMatterOver(mark.notice.kind, session, mark.wasTrue))
            over.append(mark.notice.id);
    }
    return !over.isEmpty() && remove(over);
}

QSet<QString> NoticeMarks::sessions() const
{
    QSet<QString> ids;
    for (const Mark &mark : m_marks)
        ids.insert(mark.notice.sessionId);
    return ids;
}

const Notice *NoticeMarks::of(const QString &session, Time now) const
{
    for (const Mark &mark : m_marks | std::views::reverse) {
        if (mark.notice.sessionId == session && now - mark.notice.time < kShown)
            return &mark.notice;
    }
    return nullptr;
}

} // namespace highraven
