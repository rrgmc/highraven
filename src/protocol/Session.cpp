#include "protocol/Session.h"

#include "protocol/Json.h"

#include <QSet>

#include <algorithm>
#include <array>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Longer than any rest, and short enough to reckon with in milliseconds.
constexpr qint64 kMaxRest = 1'000'000'000;
// Checks that go on are polled every minute, or every 5 or 15 (docs/collector.md, "What is
// polled"). After longer than this nobody knows whether they still do.
constexpr auto kChecksKnownFor = std::chrono::minutes(20);

qint64 restAt(const QJsonObject &json, QLatin1StringView key)
{
    return std::clamp<qint64>(json.value(key).toInteger(), 0, kMaxRest);
}

} // namespace

void WorkTimes::writeTo(QJsonObject &json) const
{
    put(json, "worked_seconds"_L1, worked);
    put(json, "waiting_seconds"_L1, waiting);
    put(json, "idle_seconds"_L1, idle);
    put(json, "background_seconds"_L1, background);
}

WorkTimes WorkTimes::readFrom(const QJsonObject &json)
{
    return {json.value("worked_seconds"_L1).toInteger(),
            json.value("waiting_seconds"_L1).toInteger(), json.value("idle_seconds"_L1).toInteger(),
            json.value("background_seconds"_L1).toInteger()};
}

QJsonObject PullLink::toJson() const
{
    QJsonObject json{{"url"_L1, url}, {"repo"_L1, repo}, {"number"_L1, number}};
    put(json, "linked_at"_L1, linkedAt);
    return json;
}

PullLink PullLink::fromJson(const QJsonObject &json)
{
    return {json.value("url"_L1).toString(), json.value("repo"_L1).toString(),
            json.value("number"_L1).toInt(), timeAt(json, "linked_at"_L1)};
}

QJsonObject TasksEstimate::toJson() const
{
    return {{"after"_L1, after}, {"least"_L1, least}, {"most"_L1, most}};
}

TasksEstimate TasksEstimate::fromJson(const QJsonObject &json)
{
    return {restAt(json, "after"_L1), restAt(json, "least"_L1), restAt(json, "most"_L1)};
}

Time Session::stepsDoneAt() const
{
    const Task *current = currentTask(tasks);
    return current && isSet(current->startedAt) ? current->startedAt : tasksAt;
}

std::optional<Session::ListLeft> Session::listLeft(Time now) const
{
    using std::chrono::seconds;
    const bool goesOn = state == SessionState::Working || state == SessionState::Background;
    if (!goesOn || isSet(tasksRest.since) || isOver(tasks) || tasksMayBeOutOfDate())
        return std::nullopt;
    const seconds worked =
        std::max(seconds(0), std::chrono::duration_cast<seconds>(now - stepsDoneAt()) -
                                 seconds(tasksRest.step));
    const TasksEstimate *latest = nullptr;
    for (const TasksEstimate &estimate : tasksEstimates) {
        if (seconds(estimate.after) <= worked)
            latest = &estimate;
    }
    if (!latest)
        return std::nullopt;
    const seconds since = worked - seconds(latest->after);
    const seconds most = seconds(latest->most) - since;
    if (most <= seconds(0))
        return std::nullopt; // it takes longer than all that it could go by
    return ListLeft{std::max(seconds(0), seconds(latest->least) - since), most};
}

std::optional<std::chrono::milliseconds> Session::leftAtPace(Time now) const
{
    using std::chrono::milliseconds;
    using std::chrono::seconds;
    const int done = completedTasks(tasks);
    if (state == SessionState::Ended || !isSet(tasksSince) || done == 0 || isOver(tasks) ||
        tasksMayBeOutOfDate())
        return std::nullopt;
    // Only the time that the session worked counts, for the finished steps and for the current one.
    const Task *current = currentTask(tasks);
    const milliseconds perStep =
        std::max(milliseconds(0), stepsDoneAt() - tasksSince - seconds(tasksRest.done)) / done;
    const auto pending = std::ranges::count(tasks, Task::Status::Pending, &Task::status);
    milliseconds left = perStep * (pending + (current ? 1 : 0));
    if (current && isSet(current->startedAt)) {
        const Time until = isSet(tasksRest.since) ? std::min(tasksRest.since, now) : now;
        left -= std::max(milliseconds(0), until - current->startedAt - seconds(tasksRest.step));
    }
    return std::max(milliseconds(0), left);
}

bool Session::isProgressOutdated(Time now) const
{
    return wasAskedSinceReport() &&
           now >= progressCountsFrom() + 2 * std::chrono::seconds(progress->everySeconds);
}

bool Session::hasReportToShow(Time now) const
{
    if (!progress || !wasAskedSinceReport())
        return progress.has_value();
    const std::chrono::seconds every(progress->everySeconds);
    const std::chrono::seconds shows =
        every.count() > 0 ? kIntervalsShown * every : kOutdatedReportShows;
    // One that was all done says nothing of what I asked since.
    return progress->percent != 100 && now < progressCountsFrom() + shows;
}

std::optional<ReportSchedule> Session::progressSchedule(Time now) const
{
    if (!progress || state == SessionState::Ended)
        return std::nullopt;
    return scheduleAfter(progressCountsFrom(), progress->everySeconds, progress->until, now);
}

std::optional<ReportSchedule> Session::summarySchedule(Time now) const
{
    if (summary.isEmpty() || state == SessionState::Ended)
        return std::nullopt;
    return scheduleAfter(std::max(summaryAt, summaryResumedAt), summaryEverySeconds, summaryUntil,
                         now);
}

std::optional<std::chrono::seconds> Session::reportedLeft(Time now) const
{
    if (!progress || progress->etaSeconds == 0 || progress->percent == 100 || !isSet(progressAt) ||
        state == SessionState::Ended || isProgressOutdated(now))
        return std::nullopt;
    // The work has not begun, and nobody knows when it will.
    if (!progress->after.isEmpty())
        return std::chrono::seconds(progress->etaSeconds);
    // While nothing goes on, the work that is left stays as much as it was.
    const bool isStopped = state == SessionState::Finished || state == SessionState::Idle ||
                           state == SessionState::NeedsInput || state == SessionState::Error;
    const Time until = isStopped && isSet(stateSince) ? std::min(stateSince, now) : now;
    const Time from = progressCountsFrom();
    const auto left =
        std::chrono::seconds(progress->etaSeconds) -
        std::chrono::duration_cast<std::chrono::seconds>(std::max(until, from) - from);
    if (left > std::chrono::seconds(0))
        return left;
    // Overdue is only what goes on, and is not all done by its count either.
    const bool isAllDone =
        !progress->percent && progress->total > 0 && progress->done == progress->total;
    return isStopped || isAllDone ? std::nullopt : std::optional(left);
}

std::optional<std::chrono::seconds> Session::checksLeft(Time now) const
{
    std::optional<std::chrono::seconds> longest;
    for (const auto &[checks, polledAt] : goingChecks(now))
        longest = std::max(longest, checks->left(polledAt, now));
    return longest;
}

QList<Session::GoingChecks> Session::goingChecks(Time now) const
{
    QList<GoingChecks> going;
    QSet<QString> commits;
    const auto add = [&](const std::optional<Checks> &checks, const QString &sha, Time polledAt) {
        if (!checks || !checks->goOn() || (isSet(polledAt) && now - polledAt >= kChecksKnownFor))
            return;
        if (!sha.isEmpty()) {
            if (commits.contains(sha))
                return;
            commits.insert(sha);
        }
        going.append({&*checks, polledAt});
    };
    for (const RepoStatus &repo : forge) {
        for (const PullStatus &pull : repo.pulls) {
            if (pull.isOpen())
                add(pull.checks, pull.headSha, pull.polledAt);
        }
        for (const TagStatus &tag : repo.tags)
            add(tag.checks, tag.sha, tag.polledAt);
        if (repo.commit && !repo.commit->isOnDefaultBranch)
            add(repo.commit->checks, repo.commit->sha, repo.commit->polledAt);
    }
    return going;
}

std::optional<ShownProgress> Session::checksProgress(Time now) const
{
    if (state == SessionState::Ended)
        return std::nullopt;
    // Where it stopped in its list says more. One at work gets here with no step of it going on.
    if (state != SessionState::Working && completedTasks(tasks) < tasks.size())
        return std::nullopt;
    const QList<GoingChecks> going = goingChecks(now);
    if (going.isEmpty())
        return std::nullopt;
    ShownProgress shown{.source = ShownProgress::Source::Checks};
    QList<Checks::Job> pieces;
    bool areAllKnown = true;
    for (const auto &[checks, polledAt] : going) {
        shown.done += checks->done();
        shown.total += checks->counted();
        shown.left = std::max(shown.left, checks->left(polledAt, now));
        pieces += checks->pieces();
        areAllKnown = areAllKnown && !checks->pieces().isEmpty();
    }
    shown.percent = percentOf(shown.done, shown.total);
    shown.isLeftAtLeast = shown.left.has_value(); // other jobs may follow those that run
    if (!areAllKnown || pieces.size() > kMostDrawnSteps)
        return shown;
    // Those of several commits in one order: done, running, queued.
    const auto rank = [](const Checks::Job &job) {
        return job.state == "passed"_L1    ? 0
               : job.state == "failed"_L1  ? 1
               : job.state == "running"_L1 ? 2
                                           : 3;
    };
    std::ranges::stable_sort(pieces, {}, rank);
    for (const Checks::Job &job : std::as_const(pieces)) {
        using Status = Task::Status;
        constexpr std::array statuses{Status::Completed, Status::Failed, Status::InProgress,
                                      Status::Pending};
        shown.steps.append(statuses.at(size_t(rank(job))));
        shown.shares.append(job.share(now));
    }
    return shown;
}

ShownProgress Session::tasksProgress() const
{
    ShownProgress shown;
    shown.done = completedTasks(tasks);
    shown.total = int(tasks.size());
    shown.percent = percentOf(shown.done, shown.total);
    if (shown.total <= kMostDrawnSteps) {
        for (const Task &task : tasks)
            shown.steps.append(task.status);
    }
    return shown;
}

std::optional<ShownProgress> Session::stoppedProgress(Time now) const
{
    if (state == SessionState::Working || state == SessionState::Ended ||
        completedTasks(tasks) == tasks.size())
        return std::nullopt;
    if (progressAt >= tasksAt && hasReportToShow(now))
        return std::nullopt;
    ShownProgress shown = tasksProgress();
    shown.isOld = true;
    addLeft(shown, now);
    return shown;
}

std::optional<ShownProgress> Session::shownLeft(Time now) const
{
    auto shown = shownProgress(now);
    if (!shown || !shown->left)
        shown = stoppedProgress(now);
    if (shown && shown->left)
        return shown;
    if (state == SessionState::Ended)
        return std::nullopt;
    ShownProgress queued{.source = ShownProgress::Source::Checks};
    for (const RepoStatus &repo : forge) {
        for (const PullStatus &pull : repo.pulls) {
            if (!isSet(pull.polledAt) || now - pull.polledAt < kChecksKnownFor)
                queued.left = std::max(queued.left, pull.queueLeft(now));
        }
    }
    return queued.left ? std::optional(queued) : std::nullopt;
}

void Session::addLeft(ShownProgress &shown, Time now) const
{
    using std::chrono::seconds;
    // That its own time is over says more than a guess by other lists.
    const auto list = shown.left ? std::nullopt : listLeft(now);
    // Work goes on after the checks as a rule, so theirs is the least that it takes.
    const auto checks = checksLeft(now);
    if (list && (!checks || *checks <= list->most)) {
        shown.left = list->most;
        shown.leftFrom = std::max(list->least, checks.value_or(seconds(0)));
    } else if (checks && (!shown.left || *checks > seconds(0))) {
        shown.left = checks;
        shown.isLeftAtLeast = true;
    }
}

std::optional<ShownProgress> Session::shownProgress(Time now) const
{
    using Source = ShownProgress::Source;
    // In another state the list says where it stopped, not what goes on.
    const Task *step = state == SessionState::Working ? currentTask(tasks) : nullptr;
    const bool hasReport = hasReportToShow(now);
    if (!hasReport && !step)
        return checksProgress(now);

    const auto withLeft = [this, now](ShownProgress shown) {
        if (shown.hasReport())
            shown.left = reportedLeft(now);
        if (shown.left)
            shown.leftAfter = progress->after;
        const bool hasOwn = shown.left && !shown.isOverdue();
        if (!hasOwn && !shown.isShareOld() && shown.percent != 100 && state != SessionState::Ended)
            addLeft(shown, now);
        return shown;
    };

    ShownProgress shown = step ? tasksProgress() : ShownProgress();
    // A report that is out of date gives way to the list.
    shown.source = !hasReport                ? Source::Tasks
                   : !step                   ? Source::Report
                   : isProgressOutdated(now) ? Source::Tasks
                                             : Source::Both;
    if (shown.hasTasks()) {
        shown.step = step->text;
        shown.isOld = tasksMayBeOutOfDate();
    }
    if (!shown.hasReport())
        return withLeft(shown);

    std::optional<int> reported = progress->percent;
    if (!reported && progress->total > 0)
        reported = percentOf(progress->done, progress->total);
    if (shown.source == Source::Both) {
        // The list counts for the share only when it is true, and work of it that goes on is not
        // all done.
        if (shown.isOld || (progress->percent && *progress->percent < 100)) {
            shown.percent = reported;
            shown.isGuess = progress->isGuess;
        }
        const QString said = shown.isOld             ? progress->current()
                             : progressAt >= tasksAt ? progress->now
                                                     : QString();
        if (!said.isEmpty()) {
            shown.step = said;
            shown.isStepReported = true;
        }
        return withLeft(shown);
    }
    shown.percent = reported;
    shown.isGuess = progress->isGuess;
    shown.done = progress->done;
    shown.total = progress->total;
    shown.step = progress->current();
    shown.isStepReported = true;
    shown.isOld = isProgressOutdated(now);
    return withLeft(shown);
}

QJsonObject SubagentRun::toJson() const
{
    QJsonObject json;
    put(json, "id"_L1, id);
    put(json, "type"_L1, type);
    put(json, "task"_L1, task);
    put(json, "parent"_L1, parentId);
    put(json, "effort"_L1, effort);
    put(json, "started_at"_L1, startedAt);
    put(json, "ended_at"_L1, endedAt);
    return json;
}

SubagentRun SubagentRun::fromJson(const QJsonObject &json)
{
    return {.id = json.value("id"_L1).toString(),
            .type = json.value("type"_L1).toString(),
            .task = json.value("task"_L1).toString(),
            .parentId = json.value("parent"_L1).toString(),
            .effort = json.value("effort"_L1).toString(),
            .startedAt = timeAt(json, "started_at"_L1),
            .endedAt = timeAt(json, "ended_at"_L1)};
}

QJsonObject Session::toJson() const
{
    QJsonObject json;
    if (!agentData.isEmpty())
        json.insert(agent, agentData); // first, so that it never takes the place of a field
    put(json, "id"_L1, id);
    put(json, "agent"_L1, agent);
    put(json, "agent_version"_L1, agentVersion);
    put(json, "machine"_L1, machine);
    put(json, "account"_L1, account);
    put(json, "account_id"_L1, accountId);
    put(json, "account_place"_L1, accountPlace);
    put(json, "project"_L1, project);
    put(json, "cwd"_L1, cwd);
    put(json, "title"_L1, title);
    put(json, "title_source"_L1, toText(titleSource));
    put(json, "renamed"_L1, isRenamed);
    put(json, "original_title"_L1, originalTitle);
    put(json, "state"_L1, toText(state));
    put(json, "state_since"_L1, stateSince);
    put(json, "state_event"_L1, stateEvent);
    put(json, "state_origin"_L1, toText(stateOrigin));
    put(json, "state_confidence"_L1, toText(stateConfidence));
    put(json, "state_event_at"_L1, stateEventAt);
    if (needs)
        json.insert("needs"_L1, needs->toJson());
    put(json, "still_asks"_L1, stillAsks);
    if (failure)
        json.insert("failure"_L1, failure->toJson());
    put(json, "stop_reason"_L1, stopReason);
    put(json, "subagents"_L1, qint64(subagents));
    if (!subagentRuns.isEmpty())
        json.insert("subagent_runs"_L1, toJsonArray(subagentRuns));
    put(json, "wait_pr"_L1, waitPr);
    put(json, "background"_L1, background);
    put(json, "offers_archive"_L1, offersArchive);
    put(json, "wait_since"_L1, waitSince);
    put(json, "started_at"_L1, startedAt);
    put(json, "last_event_at"_L1, lastEventAt);
    put(json, "last_prompt_at"_L1, lastPromptAt);
    put(json, "my_prompt_at"_L1, myPromptAt);
    put(json, "summary"_L1, summary);
    put(json, "summary_at"_L1, summaryAt);
    put(json, "summary_source"_L1, toText(summarySource));
    put(json, "summary_every_seconds"_L1, qint64(summaryEverySeconds));
    put(json, "summary_until"_L1, summaryUntil);
    put(json, "summary_resumed_at"_L1, summaryResumedAt);
    if (progress) {
        json.insert("progress"_L1, progress->toJson());
        put(json, "progress_at"_L1, progressAt);
        put(json, "progress_resumed_at"_L1, progressResumedAt);
    }
    if (!repos.isEmpty())
        json.insert("repos"_L1, toJsonArray(repos));
    if (!pulls.isEmpty())
        json.insert("pulls"_L1, toJsonArray(pulls));
    if (!tags.isEmpty())
        json.insert("tags"_L1, toJsonArray(tags));
    if (!pushes.isEmpty())
        json.insert("pushes"_L1, toJsonArray(pushes));
    if (!forge.isEmpty())
        json.insert("forge"_L1, toJsonArray(forge));
    if (tokens)
        json.insert("tokens"_L1, tokens->toJson());
    if (cache)
        json.insert("cache"_L1, cache->toJson());
    if (!open.isEmpty())
        json.insert("open"_L1, open.toJson());
    if (!tasks.isEmpty()) {
        json.insert("tasks"_L1, toJsonArray(tasks));
        put(json, "tasks_at"_L1, tasksAt);
        put(json, "tasks_confirmed_at"_L1, tasksConfirmedAt);
        put(json, "tasks_since"_L1, tasksSince);
        put(json, "tasks_rest_seconds"_L1, tasksRest.done);
        put(json, "step_rest_seconds"_L1, tasksRest.step);
        put(json, "rest_since"_L1, tasksRest.since);
        if (!tasksEstimates.isEmpty())
            json.insert("tasks_estimates"_L1, toJsonArray(tasksEstimates));
    }
    put(json, "compacted_at"_L1, compactedAt);
    put(json, "unreadable"_L1, unreadable);
    if (capabilities)
        json.insert("capabilities"_L1, capabilities->toJson());
    if (status.kind != SessionStatus::Kind::Unknown)
        json.insert("status"_L1, status.toJson());
    if (work)
        json.insert("work"_L1, work->toJson());
    put(json, "wait"_L1, wait);
    if (attention)
        json.insert("attention"_L1, attention->toJson());
    put(json, "unseen_since"_L1, unseenSince);
    put(json, "seen_until"_L1, seenUntil);
    put(json, "switches"_L1, switches);
    put(json, "stuck"_L1, stuck);
    put(json, "stale"_L1, stale);
    put(json, "archived"_L1, archived);
    json.insert("category"_L1, category.toJson());
    times.writeTo(json);
    return json;
}

Session Session::fromJson(const QJsonObject &json)
{
    Session session;
    session.id = json.value("id"_L1).toString();
    session.agent = json.value("agent"_L1).toString();
    session.agentVersion = json.value("agent_version"_L1).toString();
    session.machine = json.value("machine"_L1).toString();
    session.account = json.value("account"_L1).toString();
    session.accountId = json.value("account_id"_L1).toString();
    session.accountPlace = json.value("account_place"_L1).toString();
    session.project = json.value("project"_L1).toString();
    session.cwd = json.value("cwd"_L1).toString();
    session.title = json.value("title"_L1).toString();
    session.titleSource = titleSourceFromText(json.value("title_source"_L1).toString());
    session.isRenamed = json.value("renamed"_L1).toBool();
    if (session.isRenamed)
        session.originalTitle = json.value("original_title"_L1).toString();
    // A state that only a newer collector knows reads as Unknown.
    session.state =
        sessionStateFromText(json.value("state"_L1).toString()).value_or(SessionState::Unknown);
    session.stateSince = timeAt(json, "state_since"_L1);
    session.stateEvent = json.value("state_event"_L1).toString();
    session.stateOrigin = eventOriginFromText(json.value("state_origin"_L1).toString());
    session.stateConfidence = confidenceFromText(json.value("state_confidence"_L1).toString());
    session.stateEventAt = timeAt(json, "state_event_at"_L1);
    if (json.value("needs"_L1).isObject())
        session.needs = Needs::fromJson(json.value("needs"_L1).toObject());
    session.stillAsks = json.value("still_asks"_L1).toBool();
    if (json.value("failure"_L1).isObject())
        session.failure = Failure::fromJson(json.value("failure"_L1).toObject());
    session.stopReason = json.value("stop_reason"_L1).toString();
    session.subagents = json.value("subagents"_L1).toInt();
    session.subagentRuns = fromJsonArray<SubagentRun>(json.value("subagent_runs"_L1).toArray());
    session.waitPr = json.value("wait_pr"_L1).toString();
    session.background = json.value("background"_L1).toBool();
    session.offersArchive = json.value("offers_archive"_L1).toBool();
    session.waitSince = timeAt(json, "wait_since"_L1);
    session.startedAt = timeAt(json, "started_at"_L1);
    session.lastEventAt = timeAt(json, "last_event_at"_L1);
    session.lastPromptAt = timeAt(json, "last_prompt_at"_L1);
    session.myPromptAt = timeAt(json, "my_prompt_at"_L1);
    session.summary = json.value("summary"_L1).toString();
    session.summaryAt = timeAt(json, "summary_at"_L1);
    session.summarySource = summarySourceFromText(json.value("summary_source"_L1).toString());
    session.summaryEverySeconds = reportSeconds(json, "summary_every_seconds"_L1);
    if (session.summaryEverySeconds > 0)
        session.summaryUntil = timeAt(json, "summary_until"_L1);
    session.summaryResumedAt = timeAt(json, "summary_resumed_at"_L1);
    session.progress = Progress::fromJson(json.value("progress"_L1).toObject());
    if (session.progress) {
        session.progressAt = timeAt(json, "progress_at"_L1);
        session.progressResumedAt = timeAt(json, "progress_resumed_at"_L1);
    }
    session.repos = fromJsonArray<Repo>(json.value("repos"_L1).toArray());
    session.pulls = fromJsonArray<PullLink>(json.value("pulls"_L1).toArray());
    const QJsonArray tags = json.value("tags"_L1).toArray();
    for (const auto &value : tags) {
        if (const auto tag = TagLink::fromJson(value.toObject()))
            session.tags.append(*tag);
    }
    const QJsonArray pushes = json.value("pushes"_L1).toArray();
    for (const auto &value : pushes) {
        if (const auto push = BranchPush::fromJson(value.toObject()))
            session.pushes.append(*push);
    }
    session.forge = fromJsonArray<RepoStatus>(json.value("forge"_L1).toArray());
    if (json.value("tokens"_L1).isObject())
        session.tokens = Tokens::fromJson(json.value("tokens"_L1).toObject());
    session.cache = ContextCache::fromJson(json.value("cache"_L1).toObject());
    session.open = OpenLinks::fromJson(json.value("open"_L1).toObject());
    session.tasks = tasksFromJson(json.value("tasks"_L1).toArray());
    if (!session.tasks.isEmpty()) {
        session.tasksAt = timeAt(json, "tasks_at"_L1);
        session.tasksConfirmedAt = timeAt(json, "tasks_confirmed_at"_L1);
        session.tasksSince = timeAt(json, "tasks_since"_L1);
        session.tasksRest = {restAt(json, "tasks_rest_seconds"_L1),
                             restAt(json, "step_rest_seconds"_L1), timeAt(json, "rest_since"_L1)};
        session.tasksEstimates =
            fromJsonArray<TasksEstimate>(json.value("tasks_estimates"_L1).toArray());
    }
    session.compactedAt = timeAt(json, "compacted_at"_L1);
    session.unreadable = textsAt(json, "unreadable"_L1);
    if (json.value("capabilities"_L1).isObject())
        session.capabilities = Capabilities::fromJson(json.value("capabilities"_L1).toObject());
    session.agentData = json.value(session.agent).toObject();
    session.wait = json.value("wait"_L1).toString();
    if (json.value("attention"_L1).isObject())
        session.attention = SessionAttention::fromJson(json.value("attention"_L1).toObject());
    session.unseenSince = timeAt(json, "unseen_since"_L1);
    session.seenUntil = timeAt(json, "seen_until"_L1);
    session.switches = textsAt(json, "switches"_L1);
    session.stuck = json.value("stuck"_L1).toBool();
    session.stale = json.value("stale"_L1).toBool();
    session.archived = json.value("archived"_L1).toBool();
    session.category = SessionCategory::fromJson(json.value("category"_L1).toObject());
    session.times = WorkTimes::readFrom(json);
    // A newer collector may tell one that is not known here.
    session.status = SessionStatus::fromJson(json.value("status"_L1).toObject());
    if (session.status.kind == SessionStatus::Kind::Unknown)
        session.status = statusOf(session);
    const WorkStatus work = WorkStatus::fromJson(json.value("work"_L1).toObject());
    if (work.kind != WorkStatus::Kind::Unknown)
        session.work = work;
    return session;
}

} // namespace highraven
