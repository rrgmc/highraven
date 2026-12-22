#include "protocol/NoticeText.h"

#include "protocol/Event.h"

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

} // namespace

QString noticeHeading(const QString &kind)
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
    if (kind == "pr_blocked"_L1)
        return words("PR blocked");
    if (kind == "ready_to_merge"_L1)
        return words("Ready to merge");
    if (kind == "all_merged"_L1)
        return words("All merged");
    if (kind == "not_landed"_L1)
        return words("Not landed");
    if (kind == "main_away"_L1)
        return words("Collector away");
    return {};
}

QString noticeTitle(const Notice &notice)
{
    const QString title = notice.title.isEmpty() ? words("a session") : notice.title;
    const QString kind = noticeHeading(notice.kind);
    return kind.isEmpty() ? title : kind + u": "_s + title;
}

QString noticePlace(const Notice &notice)
{
    QStringList parts{notice.project, notice.machine};
    parts.removeAll(QString());
    return parts.join(u", "_s);
}

QString noticeAbout(const Notice &notice)
{
    const QString asked = askedText(notice.reason, notice.question);
    return asked.isEmpty() ? statusReason(notice.status) : asked;
}

QString askedText(const QString &reason, const QString &question)
{
    if (question.isEmpty() && reason == QLatin1String(kReasonPlan))
        return words("Plan to approve");
    return question;
}

QString noticeBody(const Notice &notice)
{
    const QString place = noticePlace(notice);
    const QString about = noticeAbout(notice);
    if (about.isEmpty())
        return place;
    return place.isEmpty() ? about : about + u" ("_s + place + u')';
}

QString statusReason(const SessionStatus &status)
{
    using Reason = SessionStatus::Reason;
    const auto why = [&status]() -> QString {
        switch (status.reason) {
        case Reason::ChecksFailed:
            return words("a check failed");
        case Reason::Conflict:
            return words("conflict");
        case Reason::ChangesRequested:
            return words("changes requested");
        case Reason::Queue:
            return words("in the merge queue");
        case Reason::Checks:
            return words("waits on its checks");
        case Reason::Review:
            return words("waits on a review");
        case Reason::Forge:
            return words("not known yet whether it can be merged");
        case Reason::Open:
            return words("open");
        case Reason::Draft:
            return words("a draft");
        case Reason::NoPull:
            return words("no pull request");
        case Reason::NotPushed:
            return words("not pushed");
        case Reason::None:
            break;
        }
        return {};
    }();
    const QString what =
        status.pull.isEmpty() ? status.branch : u'#' + status.pull.section(u'/', -1);
    if (what.isEmpty() || why.isEmpty())
        return what + why;
    return what + u": "_s + why;
}

} // namespace highraven
