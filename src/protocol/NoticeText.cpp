#include "protocol/NoticeText.h"

#include "protocol/Event.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QLocale>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QString words(const char *text)
{
    return QCoreApplication::translate("Notice", text);
}

QString limitName(const QString &limit)
{
    if (limit == "five_hours"_L1)
        return words("5-hour limit");
    if (limit == "week"_L1)
        return words("Weekly limit");
    if (limit == "model_week"_L1)
        return words("Weekly limit of the model");
    return words("Usage limit");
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
    if (kind == "turn_finished"_L1)
        return words("Turn finished");
    if (kind == "main_away"_L1)
        return words("Collector away");
    return {};
}

NoticeLines noticeLines(const Notice &notice, bool showsStatus)
{
    const auto joined = [](QStringList parts) {
        parts.removeAll(QString());
        return parts.join(u": "_s);
    };
    const QString about = noticeAbout(notice);
    const QString heading = noticeHeading(notice.kind);
    const QString title = notice.title.isEmpty() ? words("a session") : notice.title;
    if (notice.project.isEmpty())
        return {joined({heading, title}), {}, about};
    const bool isQuestion = notice.kind == "needs_input"_L1 && !about.isEmpty();
    return {projectShortName(notice.project), title,
            joined({isQuestion && showsStatus ? QString() : heading, about})};
}

QString projectShortName(const QString &project)
{
    const QString name = project.section(u'/', -1, -1, QString::SectionSkipEmpty);
    return name.isEmpty() ? project : name;
}

QString noticeAbout(const Notice &notice)
{
    const QString asked = askedText(notice.reason, notice.question);
    if (!asked.isEmpty())
        return asked;
    const QString why = notice.failure ? failureText(*notice.failure, notice.time) : QString();
    return why.isEmpty() ? statusReason(notice.status) : why;
}

QString failureText(const Failure &failure, Time now)
{
    if (failure.reason == QLatin1String(kFailureLimit)) {
        const QString limit = limitName(failure.limit);
        if (!isSet(failure.until))
            return limit;
        const auto local = [](Time time) {
            return QDateTime::fromMSecsSinceEpoch(time.time_since_epoch().count());
        };
        const QDateTime until = local(failure.until);
        const QString clock = until.toString(u"HH:mm"_s);
        const bool isOver = failure.until <= now;
        if (until.date() == local(now).date())
            return (isOver ? words("%1, over since %2") : words("%1, resets at %2"))
                .arg(limit, clock);
        // The words around the month are English.
        const QString day =
            QLocale(QLocale::English, QLocale::UnitedStates).toString(until.date(), u"MMM d"_s);
        return (isOver ? words("%1, over since %2 %3") : words("%1, resets on %2 at %3"))
            .arg(limit, day, clock);
    }
    if (failure.reason == "too_many"_L1)
        return words("Too many requests at once");
    if (failure.reason == "sign_in"_L1)
        return words("Its sign-in does not work");
    if (failure.reason == "billing"_L1)
        return words("Trouble with the payment");
    if (failure.reason == "server"_L1)
        return words("The model's server failed");
    if (failure.reason == "model"_L1)
        return words("The model is not available");
    if (failure.reason == "too_long"_L1)
        return words("The reply was too long");
    if (failure.reason == "refused"_L1)
        return words("The request was refused");
    if (failure.reason == "max_steps"_L1)
        return words("It reached its limit of steps");
    if (failure.reason == "max_tokens"_L1)
        return words("It reached its limit of tokens");
    return {};
}

QString askedText(const QString &reason, const QString &question)
{
    if (question.isEmpty() && reason == QLatin1String(kReasonPlan))
        return words("Plan to approve");
    return question;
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
