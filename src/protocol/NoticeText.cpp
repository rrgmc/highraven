#include "protocol/NoticeText.h"

#include <QCoreApplication>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QString words(const char *text)
{
    return QCoreApplication::translate("Notice", text);
}

// Of a kind that this version does not know, only the title shows.
QString heading(const QString &kind)
{
    if (kind == "needs_input"_L1)
        return words("Needs input");
    if (kind == "may_need_input"_L1)
        return words("May need input");
    if (kind == "error"_L1)
        return words("Error");
    if (kind == "stuck"_L1)
        return words("Possibly stuck");
    if (kind == "ci_failed"_L1)
        return words("CI failed");
    if (kind == "pr_merged"_L1)
        return words("Merged");
    if (kind == "main_away"_L1)
        return words("Collector away");
    return {};
}

} // namespace

QString noticeTitle(const Notice &notice)
{
    const QString title = notice.title.isEmpty() ? words("a session") : notice.title;
    const QString kind = heading(notice.kind);
    return kind.isEmpty() ? title : kind + u": "_s + title;
}

QString noticePlace(const Notice &notice)
{
    QStringList parts{notice.project, notice.machine};
    parts.removeAll(QString());
    return parts.join(u", "_s);
}

QString noticeBody(const Notice &notice)
{
    const QString place = noticePlace(notice);
    if (notice.question.isEmpty())
        return place;
    return place.isEmpty() ? notice.question : notice.question + u" ("_s + place + u')';
}

} // namespace highraven
