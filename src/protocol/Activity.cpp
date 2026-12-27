#include "protocol/Activity.h"

#include "protocol/Json.h"
#include "protocol/Names.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr NameOf<ActivityKind> kKinds[] = {
    {ActivityKind::Start, "start"_L1},     {ActivityKind::State, "state"_L1},
    {ActivityKind::Stuck, "stuck"_L1},     {ActivityKind::Summary, "summary"_L1},
    {ActivityKind::Notice, "notice"_L1},   {ActivityKind::End, "end"_L1},
    {ActivityKind::Need, "need"_L1},       {ActivityKind::Steps, "steps"_L1},
    {ActivityKind::Pull, "pull"_L1},       {ActivityKind::Tag, "tag"_L1},
    {ActivityKind::Compact, "compact"_L1},
};

} // namespace

QString toText(ActivityKind kind)
{
    return nameOf(kKinds, kind);
}

std::optional<ActivityKind> activityKindFromText(QStringView text)
{
    return valueOf(kKinds, text);
}

bool isDetail(ActivityKind kind)
{
    switch (kind) {
    case ActivityKind::Need:
    case ActivityKind::Steps:
    case ActivityKind::Pull:
    case ActivityKind::Tag:
    case ActivityKind::Compact:
        return true;
    case ActivityKind::Start:
    case ActivityKind::State:
    case ActivityKind::Stuck:
    case ActivityKind::Summary:
    case ActivityKind::Notice:
    case ActivityKind::End:
        break;
    }
    return false;
}

QList<Activity> sinceLook(const QList<Activity> &entries, const QList<RepoStatus> &forge, Time look)
{
    if (!isSet(look))
        return {};
    QStringList merged;
    for (const RepoStatus &repo : forge) {
        for (const PullStatus &pull : repo.pulls) {
            const Time at = isSet(pull.mergedAt) ? pull.mergedAt : pull.mergeSeenAt;
            if (pull.state == "merged"_L1 && at > look && !merged.contains(pull.url))
                merged.append(pull.url);
        }
    }
    Activity steps;
    steps.kind = ActivityKind::Steps;
    QList<Activity> pulls;
    QList<Activity> needs;
    std::optional<Activity> summary;
    for (auto entry = entries.rbegin(); entry != entries.rend(); ++entry) {
        if (entry->time <= look)
            continue;
        if (entry->kind == ActivityKind::Steps)
            steps.steps += entry->steps;
        else if (entry->kind == ActivityKind::Pull && !merged.contains(entry->pull))
            pulls.append(*entry);
        else if (entry->kind == ActivityKind::Summary)
            summary = *entry;
        else if (entry->kind == ActivityKind::Need && !entry->failure &&
                 (!entry->question.isEmpty() || entry->reason == QLatin1StringView(kReasonPlan))) {
            const bool isKnown = std::ranges::any_of(needs, [&](const Activity &one) {
                return one.question == entry->question && one.reason == entry->reason;
            });
            if (!isKnown)
                needs.append(*entry);
        }
    }
    QList<Activity> all;
    if (!steps.steps.isEmpty())
        all.append(steps);
    all += pulls;
    for (const QString &url : std::as_const(merged)) {
        Activity pull;
        pull.kind = ActivityKind::Pull;
        pull.pull = url;
        pull.isMerged = true;
        all.append(pull);
    }
    all += needs;
    if (summary)
        all.append(*summary);
    return all;
}

QJsonObject Activity::toJson() const
{
    QJsonObject json{{"cursor"_L1, cursor},
                     {"time"_L1, timeToText(time)},
                     {"kind"_L1, toText(kind)},
                     {"state"_L1, toText(state)},
                     {"session"_L1, sessionId}};
    put(json, "inferred"_L1, isInferred);
    if (from)
        json.insert("from"_L1, toText(*from));
    put(json, "my_prompt"_L1, isMyPrompt);
    put(json, "summary"_L1, summary);
    put(json, "summary_source"_L1, toText(summarySource));
    put(json, "detail"_L1, detail);
    put(json, "question"_L1, question);
    put(json, "reason"_L1, reason);
    if (failure)
        json.insert("failure"_L1, failure->toJson());
    put(json, "tool"_L1, tool);
    put(json, "steps"_L1, steps);
    put(json, "pull"_L1, pull);
    put(json, "repo"_L1, repo);
    put(json, "tag"_L1, tag);
    if (status.kind != SessionStatus::Kind::Unknown)
        json.insert("status"_L1, status.toJson());
    put(json, "subagents"_L1, qint64(subagents));
    put(json, "wait_pr"_L1, waitPr);
    put(json, "background"_L1, background);
    put(json, "title"_L1, title);
    put(json, "project"_L1, project);
    put(json, "machine"_L1, machine);
    put(json, "account"_L1, account);
    return json;
}

Activity Activity::fromJson(const QJsonObject &json)
{
    Activity activity;
    activity.cursor = json.value("cursor"_L1).toString();
    activity.time = timeAt(json, "time"_L1);
    activity.kind =
        activityKindFromText(json.value("kind"_L1).toString()).value_or(ActivityKind::State);
    activity.state =
        sessionStateFromText(json.value("state"_L1).toString()).value_or(SessionState::Unknown);
    activity.isInferred = json.value("inferred"_L1).toBool();
    activity.from = sessionStateFromText(json.value("from"_L1).toString());
    activity.isMyPrompt = json.value("my_prompt"_L1).toBool();
    activity.summary = json.value("summary"_L1).toString();
    activity.summarySource = summarySourceFromText(json.value("summary_source"_L1).toString());
    activity.detail = json.value("detail"_L1).toString();
    activity.question = json.value("question"_L1).toString();
    activity.reason = json.value("reason"_L1).toString();
    if (json.value("failure"_L1).isObject())
        activity.failure = Failure::fromJson(json.value("failure"_L1).toObject());
    activity.tool = json.value("tool"_L1).toString();
    activity.steps = textsAt(json, "steps"_L1);
    activity.pull = json.value("pull"_L1).toString();
    activity.repo = json.value("repo"_L1).toString();
    activity.tag = json.value("tag"_L1).toString();
    activity.status = SessionStatus::fromJson(json.value("status"_L1).toObject());
    activity.subagents = json.value("subagents"_L1).toInt();
    activity.waitPr = json.value("wait_pr"_L1).toString();
    activity.background = json.value("background"_L1).toBool();
    activity.sessionId = json.value("session"_L1).toString();
    activity.title = json.value("title"_L1).toString();
    activity.project = json.value("project"_L1).toString();
    activity.machine = json.value("machine"_L1).toString();
    activity.account = json.value("account"_L1).toString();
    return activity;
}

QJsonObject ActivityPage::toJson() const
{
    QJsonObject json{{"entries"_L1, toJsonArray(entries)}};
    put(json, "more"_L1, more);
    put(json, "log_start"_L1, logStart);
    return json;
}

ActivityPage ActivityPage::fromJson(const QJsonObject &json)
{
    return {fromJsonArray<Activity>(json.value("entries"_L1).toArray()),
            json.value("more"_L1).toString(), timeAt(json, "log_start"_L1)};
}

QJsonObject WorkDay::toJson() const
{
    QJsonObject json{{"day"_L1, day}};
    times.writeTo(json);
    return json;
}

WorkDay WorkDay::fromJson(const QJsonObject &json)
{
    return {json.value("day"_L1).toString(), WorkTimes::readFrom(json)};
}

QJsonObject SessionHistory::toJson() const
{
    QJsonObject json = page.toJson();
    put(json, "start_is_cut"_L1, startIsCut);
    json.insert("days"_L1, toJsonArray(days));
    return json;
}

SessionHistory SessionHistory::fromJson(const QJsonObject &json)
{
    return {ActivityPage::fromJson(json), json.value("start_is_cut"_L1).toBool(),
            fromJsonArray<WorkDay>(json.value("days"_L1).toArray())};
}

} // namespace highraven
