#include "protocol/NoticeMatter.h"

#include "protocol/Session.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

bool isQuestion(const QString &kind)
{
    return kind == "needs_input"_L1 || kind == "may_need_input"_L1;
}

} // namespace

bool isSameMatter(const QString &kind, const QString &other)
{
    return kind == other || (isQuestion(kind) && isQuestion(other));
}

bool isMatterSettled(const QString &kind, const Session *session)
{
    if (!session)
        return true;
    using Kind = SessionStatus::Kind;
    const auto isNoMore = [session](Kind what) {
        const Kind now = session->status.kind;
        // A question comes before a pull request, which may be as it was behind it.
        if (now == what || now == Kind::NeedsYou || now == Kind::SetAside || now == Kind::Unknown)
            return false;
        return !session->statusAfterWork || session->statusAfterWork->kind != what;
    };
    // I put off what it waits for: it notifies again when it needs me for something else.
    if (session->isSetAside() && (isQuestion(kind) || kind == "error"_L1 || kind == "stuck"_L1))
        return true;
    if (isQuestion(kind))
        return session->state != SessionState::NeedsInput && !session->asksMeanwhile() &&
               !session->stillAsks;
    if (kind == "error"_L1)
        return session->state != SessionState::Error;
    if (kind == "stuck"_L1)
        return !session->stuck;
    if (kind == "ci_failed"_L1 || kind == "pr_blocked"_L1)
        return isNoMore(Kind::PullBlocked);
    if (kind == "ready_to_merge"_L1)
        return isNoMore(Kind::ReadyToMerge);
    if (kind == "not_landed"_L1)
        return isNoMore(Kind::NotLanded);
    return false;
}

bool isMatterOver(const QString &kind, const Session *session, bool &wasTrue)
{
    if (!isMatterSettled(kind, session)) {
        wasTrue = true;
        return false;
    }
    return !session || kind != "ci_failed"_L1 || wasTrue;
}

} // namespace highraven
