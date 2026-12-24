#include "notices/ShownNotice.h"

#include "protocol/Notice.h"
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

ShownNotice ShownNotice::of(const Notice &notice, const QString &collector, const QString &name)
{
    return {.name = name,
            .id = notice.id,
            .collector = collector,
            .sessionId = notice.sessionId,
            .kind = notice.kind,
            .wasTrue = false};
}

bool ShownNotice::isAboutSameAs(const ShownNotice &other) const
{
    return !sessionId.isEmpty() && sessionId == other.sessionId &&
           (kind == other.kind || (isQuestion(kind) && isQuestion(other.kind)));
}

// The phones have the same rule: `isSettled` in NoticeText.kt and NoticeText.swift.
bool ShownNotice::isSettled(const Session *session) const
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
        return session->state != SessionState::NeedsInput && !session->asksMeanwhile();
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

QJsonObject ShownNotice::toJson() const
{
    return {{"name"_L1, name},         {"id"_L1, id},     {"collector"_L1, collector},
            {"session"_L1, sessionId}, {"kind"_L1, kind}, {"was_true"_L1, wasTrue}};
}

ShownNotice ShownNotice::fromJson(const QJsonObject &json)
{
    return {.name = json.value("name"_L1).toString(),
            .id = json.value("id"_L1).toInteger(),
            .collector = json.value("collector"_L1).toString(),
            .sessionId = json.value("session"_L1).toString(),
            .kind = json.value("kind"_L1).toString(),
            .wasTrue = json.value("was_true"_L1).toBool()};
}

} // namespace highraven
