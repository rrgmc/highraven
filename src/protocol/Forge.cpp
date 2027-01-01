#include "protocol/Forge.h"

#include "protocol/Json.h"
#include "protocol/Progress.h"

#include <algorithm>
#include <chrono>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// How long the checks of a new commit can take to show.
constexpr auto kChecksStart = std::chrono::minutes(2);
// While checks run, a poll comes every minute (docs/collector.md, "What is polled").
constexpr auto kNextPollWithin = std::chrono::minutes(2);

void putChecks(QJsonObject &json, const std::optional<Checks> &checks)
{
    if (checks)
        json.insert("checks"_L1, checks->toJson());
}

std::optional<Checks> checksAt(const QJsonObject &json)
{
    const QJsonValue value = json.value("checks"_L1);
    return value.isObject() ? std::optional(Checks::fromJson(value.toObject())) : std::nullopt;
}

int countAt(const QJsonObject &json, QLatin1StringView key)
{
    return std::max(0, json.value(key).toInt());
}

bool hasFailed(const std::optional<Checks> &checks)
{
    return checks && checks->failed > 0;
}

} // namespace

QJsonObject Checks::Failing::toJson() const
{
    QJsonObject json;
    put(json, "name"_L1, name);
    put(json, "url"_L1, url);
    return json;
}

Checks::Failing Checks::Failing::fromJson(const QJsonObject &json)
{
    return {json.value("name"_L1).toString(), json.value("url"_L1).toString()};
}

bool Checks::Job::isDone() const
{
    return state == "passed"_L1 || state == "failed"_L1;
}

int Checks::Job::share(Time now) const
{
    if (isDone())
        return 100;
    if (state != "running"_L1)
        return 0;
    if (tookSeconds > 0 && isSet(startedAt)) {
        const auto ran = std::chrono::duration_cast<std::chrono::seconds>(now - startedAt);
        return percentOf(ran.count(), tookSeconds);
    }
    return percentOf(stepsDone, steps);
}

QJsonObject Checks::Job::toJson() const
{
    QJsonObject json;
    put(json, "name"_L1, name);
    put(json, "state"_L1, state);
    put(json, "started_at"_L1, startedAt);
    put(json, "took_seconds"_L1, qint64(tookSeconds));
    put(json, "steps_done"_L1, qint64(stepsDone));
    put(json, "steps"_L1, qint64(steps));
    put(json, "step"_L1, step);
    return json;
}

Checks::Job Checks::Job::fromJson(const QJsonObject &json)
{
    return {.name = json.value("name"_L1).toString(),
            .state = json.value("state"_L1).toString(),
            .startedAt = timeAt(json, "started_at"_L1),
            .tookSeconds = countAt(json, "took_seconds"_L1),
            .stepsDone = countAt(json, "steps_done"_L1),
            .steps = countAt(json, "steps"_L1),
            .step = json.value("step"_L1).toString()};
}

QJsonObject Checks::toJson() const
{
    QJsonObject json;
    put(json, "state"_L1, state);
    put(json, "total"_L1, qint64(total));
    put(json, "passed"_L1, qint64(passed));
    put(json, "failed"_L1, qint64(failed));
    put(json, "running"_L1, qint64(running));
    put(json, "queued"_L1, qint64(queued));
    put(json, "skipped"_L1, qint64(skipped));
    if (!failing.isEmpty())
        json.insert("failing"_L1, toJsonArray(failing));
    if (!jobs.isEmpty())
        json.insert("jobs"_L1, toJsonArray(jobs));
    if (!stages.isEmpty())
        json.insert("stages"_L1, toJsonArray(stages));
    if (etaSeconds)
        json.insert("eta_seconds"_L1, *etaSeconds);
    put(json, "overdue"_L1, isOverdue);
    put(json, "overdue_seconds"_L1, qint64(overdueSeconds));
    return json;
}

Checks Checks::fromJson(const QJsonObject &json)
{
    Checks checks;
    checks.state = json.value("state"_L1).toString();
    checks.total = countAt(json, "total"_L1);
    checks.passed = countAt(json, "passed"_L1);
    checks.failed = countAt(json, "failed"_L1);
    checks.running = countAt(json, "running"_L1);
    checks.queued = countAt(json, "queued"_L1);
    checks.skipped = countAt(json, "skipped"_L1);
    checks.failing = fromJsonArray<Failing>(json.value("failing"_L1).toArray());
    checks.jobs = fromJsonArray<Job>(json.value("jobs"_L1).toArray());
    checks.stages = fromJsonArray<Job>(json.value("stages"_L1).toArray());
    if (const QJsonValue eta = json.value("eta_seconds"_L1); eta.isDouble())
        checks.etaSeconds = eta.toInt();
    checks.isOverdue = json.value("overdue"_L1).toBool();
    checks.overdueSeconds = countAt(json, "overdue_seconds"_L1);
    return checks;
}

std::optional<std::chrono::seconds> Checks::left(Time polledAt, Time now) const
{
    using std::chrono::seconds;
    if (!goOn() || (!isOverdue && !etaSeconds))
        return std::nullopt;
    const auto since =
        isSet(polledAt) ? std::chrono::duration_cast<seconds>(now - polledAt) : seconds(0);
    if (isOverdue)
        return overdueSeconds > 0 ? std::min(seconds(0), -seconds(overdueSeconds) - since)
                                  : seconds(0);
    const seconds rest = seconds(*etaSeconds) - since; // `left` would hide this function
    if (rest <= -kNextPollWithin)
        return std::nullopt;
    return std::max(seconds(1), rest);
}

bool PullStatus::isOpen() const
{
    return state == "open"_L1;
}

std::optional<std::chrono::seconds> PullStatus::queueLeft(Time now) const
{
    using std::chrono::seconds;
    if (!isOpen() || mergeQueue == 0 || mergeQueueSeconds == 0)
        return std::nullopt;
    const auto since =
        isSet(polledAt) ? std::chrono::duration_cast<seconds>(now - polledAt) : seconds(0);
    const seconds left = seconds(mergeQueueSeconds) - since;
    if (left <= -kNextPollWithin)
        return std::nullopt;
    return std::max(seconds(1), left);
}

bool PullStatus::mayGetChecks() const
{
    const bool hasAny =
        checks && checks->passed + checks->failed + checks->running + checks->queued > 0;
    return isOpen() && !hasAny && isSet(headSince) && polledAt - headSince < kChecksStart;
}

QJsonObject PullStatus::toJson() const
{
    QJsonObject json;
    put(json, "url"_L1, url);
    put(json, "number"_L1, qint64(number));
    put(json, "title"_L1, title);
    put(json, "state"_L1, state);
    put(json, "merged_at"_L1, mergedAt);
    put(json, "merge_seen_at"_L1, mergeSeenAt);
    put(json, "draft"_L1, draft);
    put(json, "head_branch"_L1, headBranch);
    put(json, "head_sha"_L1, headSha);
    put(json, "head_since"_L1, headSince);
    put(json, "review"_L1, review);
    put(json, "mergeable"_L1, mergeable);
    put(json, "merge_queue"_L1, qint64(mergeQueue));
    put(json, "merge_queue_seconds"_L1, qint64(mergeQueueSeconds));
    put(json, "unpushed"_L1, isUnpushed);
    put(json, "status"_L1, status);
    putChecks(json, checks);
    put(json, "polled_at"_L1, polledAt);
    return json;
}

PullStatus PullStatus::fromJson(const QJsonObject &json)
{
    PullStatus pull;
    pull.url = json.value("url"_L1).toString();
    pull.number = json.value("number"_L1).toInt();
    pull.title = json.value("title"_L1).toString();
    pull.state = json.value("state"_L1).toString();
    pull.mergedAt = timeAt(json, "merged_at"_L1);
    pull.mergeSeenAt = timeAt(json, "merge_seen_at"_L1);
    pull.draft = json.value("draft"_L1).toBool();
    pull.headBranch = json.value("head_branch"_L1).toString();
    pull.headSha = json.value("head_sha"_L1).toString();
    pull.headSince = timeAt(json, "head_since"_L1);
    pull.review = json.value("review"_L1).toString();
    pull.mergeable = json.value("mergeable"_L1).toString();
    pull.mergeQueue = countAt(json, "merge_queue"_L1);
    pull.mergeQueueSeconds = countAt(json, "merge_queue_seconds"_L1);
    pull.isUnpushed = json.value("unpushed"_L1).toBool();
    pull.status = json.value("status"_L1).toString();
    pull.checks = checksAt(json);
    pull.polledAt = timeAt(json, "polled_at"_L1);
    return pull;
}

QJsonObject CommitStatus::toJson() const
{
    QJsonObject json;
    put(json, "sha"_L1, sha);
    put(json, "default"_L1, isOnDefaultBranch);
    putChecks(json, checks);
    put(json, "status"_L1, status);
    put(json, "polled_at"_L1, polledAt);
    return json;
}

CommitStatus CommitStatus::fromJson(const QJsonObject &json)
{
    return {json.value("sha"_L1).toString(), json.value("default"_L1).toBool(), checksAt(json),
            json.value("status"_L1).toString(), timeAt(json, "polled_at"_L1)};
}

QJsonObject TagStatus::toJson() const
{
    QJsonObject json;
    put(json, "name"_L1, name);
    put(json, "url"_L1, url);
    put(json, "sha"_L1, sha);
    putChecks(json, checks);
    put(json, "status"_L1, status);
    put(json, "polled_at"_L1, polledAt);
    return json;
}

TagStatus TagStatus::fromJson(const QJsonObject &json)
{
    return {json.value("name"_L1).toString(),   json.value("url"_L1).toString(),
            json.value("sha"_L1).toString(),    checksAt(json),
            json.value("status"_L1).toString(), timeAt(json, "polled_at"_L1)};
}

QJsonObject RepoStatus::toJson() const
{
    QJsonObject json;
    put(json, "dir"_L1, dir);
    put(json, "repo"_L1, repo);
    put(json, "status"_L1, status);
    if (!pulls.isEmpty())
        json.insert("pulls"_L1, toJsonArray(pulls));
    if (commit)
        json.insert("commit"_L1, commit->toJson());
    if (!tags.isEmpty())
        json.insert("tags"_L1, toJsonArray(tags));
    if (pushed)
        json.insert("pushed"_L1, pushed->toJson());
    return json;
}

RepoStatus RepoStatus::fromJson(const QJsonObject &json)
{
    RepoStatus status;
    status.dir = json.value("dir"_L1).toString();
    status.repo = json.value("repo"_L1).toString();
    status.status = json.value("status"_L1).toString();
    status.pulls = fromJsonArray<PullStatus>(json.value("pulls"_L1).toArray());
    if (json.value("commit"_L1).isObject())
        status.commit = CommitStatus::fromJson(json.value("commit"_L1).toObject());
    status.tags = fromJsonArray<TagStatus>(json.value("tags"_L1).toArray());
    status.pushed = BranchPush::fromJson(json.value("pushed"_L1).toObject());
    return status;
}

bool hasFailingChecks(const QList<RepoStatus> &repos)
{
    return std::ranges::any_of(repos, [](const RepoStatus &repo) {
        return (repo.commit && !repo.commit->isOnDefaultBranch && hasFailed(repo.commit->checks)) ||
               std::ranges::any_of(repo.pulls,
                                   [](const PullStatus &pull) {
                                       return pull.isOpen() && hasFailed(pull.checks);
                                   }) ||
               std::ranges::any_of(repo.tags,
                                   [](const TagStatus &tag) { return hasFailed(tag.checks); });
    });
}

} // namespace highraven
