#include "protocol/Event.h"

#include "protocol/Json.h"
#include "protocol/Names.h"
#include "protocol/ProtocolVersion.h"
#include "protocol/PullRequestUrl.h"
#include "protocol/Text.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <iterator>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The longest texts that are kept, in characters, so that a broken Watcher cannot bloat the log.
constexpr qsizetype kMaxId = 200;
constexpr qsizetype kMaxWord = 100; // a version, an event's name, a reason, a machine
constexpr qsizetype kMaxPath = 1000;
constexpr qsizetype kMaxRepoName = 300;
constexpr qsizetype kMaxSha = 64;
constexpr qsizetype kMaxRepos = 10;
constexpr qsizetype kMaxPrUrls = 5;
constexpr qsizetype kMaxTags = 5;
constexpr qsizetype kMaxPushes = 5;
constexpr qsizetype kMaxUnreadable = 20;
// More than any agent runs at once: so that a wrong count cannot hold a session for long.
constexpr int kMaxRunningSubagents = 100;
constexpr qsizetype kMaxAgentData = 4096; // bytes of JSON

// In the order of a session's life, which happenedBefore() uses.
constexpr NameOf<EventType> kTypes[] = {
    {EventType::SessionStart, "session.start"_L1},
    {EventType::TurnStart, "turn.start"_L1},
    {EventType::SubagentStart, "subagent.start"_L1},
    {EventType::ToolStart, "tool.start"_L1},
    {EventType::ToolEnd, "tool.end"_L1},
    {EventType::ContextCompact, "context.compact"_L1},
    {EventType::InputRequired, "input.required"_L1},
    {EventType::SubagentEnd, "subagent.end"_L1},
    {EventType::TurnEnd, "turn.end"_L1},
    {EventType::TurnIdle, "turn.idle"_L1},
    {EventType::TurnError, "turn.error"_L1},
    {EventType::CiWaitEnd, "ci.wait.end"_L1},
    {EventType::PullRequestLink, "pr.link"_L1},
    {EventType::Summary, "summary"_L1},
    {EventType::ProgressReport, "progress"_L1},
    {EventType::Details, "details"_L1},
    {EventType::Seen, "seen"_L1},
    {EventType::SessionEnd, "session.end"_L1},
};

auto placeInLife(EventType type)
{
    return std::find_if(std::begin(kTypes), std::end(kTypes),
                        [type](const auto &entry) { return entry.first == type; });
}

constexpr NameOf<TitleSource> kTitleSources[] = {
    {TitleSource::Prompt, "prompt"_L1},
    {TitleSource::Custom, "custom"_L1},
};

constexpr NameOf<EventOrigin> kOrigins[] = {
    {EventOrigin::Hook, "hook"_L1},       {EventOrigin::Protocol, "protocol"_L1},
    {EventOrigin::Timer, "timer"_L1},     {EventOrigin::Text, "text"_L1},
    {EventOrigin::Process, "process"_L1}, {EventOrigin::Liveness, "liveness"_L1},
};

constexpr NameOf<Confidence> kConfidences[] = {
    {Confidence::Announced, "announced"_L1},
    {Confidence::Inferred, "inferred"_L1},
};

constexpr NameOf<SummarySource> kSummarySources[] = {
    {SummarySource::Auto, "auto"_L1},
    {SummarySource::Manual, "manual"_L1},
};

QString text(const QJsonObject &json, QLatin1StringView key, qsizetype maxLength)
{
    return cleanName(json.value(key).toString(), maxLength);
}

qint64 count(const QJsonObject &json, QLatin1StringView key)
{
    return qMax<qint64>(0, json.value(key).toInteger());
}

// A wait on something that is not a pull request's address is still a wait.
QString cleanWait(const QString &wait)
{
    if (wait.isEmpty() || wait == QLatin1StringView(kWaitOnRun) || PullRequestUrl::parse(wait))
        return wait;
    return QString::fromLatin1(kWaitOnCi);
}

// Reads a text that says which event or which session it is. It is never cut: two long ones that
// begin the same would become one.
bool readIdentity(const QJsonObject &json, QLatin1StringView key, qsizetype maxLength,
                  QString &field, QString &error)
{
    field = json.value(key).toString();
    if (field.isEmpty())
        error = u"%1 is missing"_s.arg(key);
    else if (field != cleanName(field, maxLength))
        error = u"%1 has over %2 characters, or odd ones"_s.arg(key).arg(maxLength);
    return error.isEmpty();
}

} // namespace

QString toText(EventType type)
{
    return nameOf(kTypes, type);
}

std::optional<EventType> eventTypeFromText(QStringView text)
{
    return valueOf(kTypes, text);
}

QString toText(TitleSource source)
{
    return nameOf(kTitleSources, source);
}

TitleSource titleSourceFromText(QStringView text)
{
    return valueOf(kTitleSources, text).value_or(TitleSource::None);
}

QString toText(SummarySource source)
{
    return nameOf(kSummarySources, source);
}

SummarySource summarySourceFromText(QStringView text)
{
    return valueOf(kSummarySources, text).value_or(SummarySource::None);
}

QString toText(EventOrigin origin)
{
    return nameOf(kOrigins, origin);
}

EventOrigin eventOriginFromText(QStringView text)
{
    return valueOf(kOrigins, text).value_or(EventOrigin::NotSaid);
}

QString toText(Confidence confidence)
{
    return nameOf(kConfidences, confidence);
}

Confidence confidenceFromText(QStringView text)
{
    return valueOf(kConfidences, text).value_or(Confidence::NotSaid);
}

QStringList cleanOptions(const QStringList &options)
{
    QStringList clean;
    for (const QString &option : options) {
        const QString line = cleanLine(option, kMaxOption);
        if (!line.isEmpty() && clean.size() < kMaxOptions)
            clean.append(line);
    }
    return clean;
}

bool Needs::isPlan() const
{
    return reason == QLatin1String(kReasonPlan);
}

QJsonObject Needs::toJson() const
{
    QJsonObject json;
    put(json, "reason"_L1, reason);
    put(json, "message"_L1, message);
    put(json, "tool"_L1, tool);
    put(json, "subagent_id"_L1, subagentId);
    if (canWait)
        json.insert("can_wait"_L1, true);
    if (!options.isEmpty())
        json.insert("options"_L1, QJsonArray::fromStringList(options));
    if (questions > 1)
        json.insert("questions"_L1, questions);
    return json;
}

Needs Needs::fromJson(const QJsonObject &json)
{
    Needs needs;
    needs.reason = text(json, "reason"_L1, kMaxWord);
    if (needs.reason.isEmpty())
        needs.reason = u"other"_s;
    needs.message = cleanLine(json.value("message"_L1).toString());
    needs.tool = text(json, "tool"_L1, kMaxId);
    needs.subagentId = text(json, "subagent_id"_L1, kMaxId);
    needs.canWait = json.value("can_wait"_L1).toBool();
    QStringList options;
    const QJsonArray given = json.value("options"_L1).toArray();
    for (const QJsonValue &option : given)
        options.append(option.toString());
    needs.options = cleanOptions(options);
    if (const int questions = json.value("questions"_L1).toInt(); questions > 1)
        needs.questions = questions;
    return needs;
}

QJsonObject Repo::toJson() const
{
    QJsonObject json;
    put(json, "dir"_L1, dir);
    put(json, "repo"_L1, repo);
    put(json, "branch"_L1, branch);
    put(json, "head_sha"_L1, headSha);
    put(json, "touched_at"_L1, touchedAt);
    put(json, "changed_at"_L1, changedAt);
    if (isWorktree)
        json.insert("worktree"_L1, true);
    put(json, "first_sha"_L1, firstSha);
    return json;
}

Repo Repo::fromJson(const QJsonObject &json)
{
    Repo repo;
    repo.dir = text(json, "dir"_L1, kMaxId);
    repo.repo = text(json, "repo"_L1, kMaxRepoName);
    repo.branch = text(json, "branch"_L1, kMaxRepoName);
    repo.headSha = text(json, "head_sha"_L1, kMaxSha);
    repo.touchedAt = timeAt(json, "touched_at"_L1);
    repo.changedAt = timeAt(json, "changed_at"_L1);
    repo.isWorktree = json.value("worktree"_L1).toBool();
    repo.firstSha = text(json, "first_sha"_L1, kMaxSha);
    return repo;
}

QJsonObject Tokens::toJson() const
{
    QJsonObject json;
    put(json, "model"_L1, model);
    put(json, "effort"_L1, effort);
    put(json, "context"_L1, context);
    put(json, "window"_L1, window);
    put(json, "input"_L1, input);
    put(json, "cache_write"_L1, cacheWrite);
    put(json, "cache_read"_L1, cacheRead);
    put(json, "output"_L1, output);
    return json;
}

Tokens Tokens::fromJson(const QJsonObject &json)
{
    Tokens tokens;
    tokens.model = text(json, "model"_L1, kMaxWord);
    tokens.effort = text(json, "effort"_L1, kMaxWord);
    tokens.context = count(json, "context"_L1);
    tokens.window = count(json, "window"_L1);
    tokens.input = count(json, "input"_L1);
    tokens.cacheWrite = count(json, "cache_write"_L1);
    tokens.cacheRead = count(json, "cache_read"_L1);
    tokens.output = count(json, "output"_L1);
    return tokens;
}

QJsonObject ContextCache::toJson() const
{
    QJsonObject json;
    put(json, "until"_L1, until);
    put(json, "tokens"_L1, tokens);
    return json;
}

std::optional<ContextCache> ContextCache::fromJson(const QJsonObject &json)
{
    const ContextCache cache{.until = timeAt(json, "until"_L1), .tokens = count(json, "tokens"_L1)};
    return isSet(cache.until) ? std::optional(cache) : std::nullopt;
}

QString Event::sessionKey() const
{
    return agent + u':' + sessionId;
}

QJsonObject Event::toJson() const
{
    QJsonObject json;
    if (!agentData.isEmpty())
        json.insert(agent, agentData); // first, so that it never takes the place of a field
    json.insert("v"_L1, protocolVersion());
    put(json, "id"_L1, id);
    put(json, "type"_L1, toText(type));
    put(json, "agent"_L1, agent);
    put(json, "agent_version"_L1, agentVersion);
    put(json, "native_event"_L1, nativeEvent);
    put(json, "origin"_L1, toText(origin));
    put(json, "confidence"_L1, toText(confidence));
    put(json, "machine"_L1, machine);
    put(json, "account_id"_L1, accountId);
    put(json, "account_place"_L1, accountPlace);
    put(json, "session_id"_L1, sessionId);
    put(json, "subagent_id"_L1, subagentId);
    put(json, "subagent_type"_L1, subagentType);
    put(json, "subagent_effort"_L1, subagentEffort);
    put(json, "subagent_task"_L1, subagentTask);
    put(json, "subagent_parent"_L1, subagentParent);
    put(json, "turn_id"_L1, turnId);
    put(json, "time"_L1, time);
    put(json, "cwd"_L1, cwd);
    put(json, "project"_L1, project);
    put(json, "title"_L1, title);
    put(json, "title_source"_L1, toText(titleSource));
    if (capabilities)
        json.insert("capabilities"_L1, capabilities->toJson());
    put(json, "source"_L1, source);
    put(json, "reason"_L1, reason);
    put(json, "last_seen_at"_L1, lastSeenAt);
    put(json, "stop_reason"_L1, stopReason);
    if (needs)
        json.insert("needs"_L1, needs->toJson());
    if (failure)
        json.insert("failure"_L1, failure->toJson());
    put(json, "tool"_L1, tool);
    put(json, "worry_after_ms"_L1, qint64(worryAfter.count()));
    if (repos)
        json.insert("repos"_L1, toJsonArray(*repos));
    if (open)
        json.insert("open"_L1, open->toJson());
    if (tasks)
        json.insert("tasks"_L1, toJsonArray(*tasks));
    if (unreadable)
        json.insert("unreadable"_L1, QJsonArray::fromStringList(*unreadable));
    put(json, "pr_urls"_L1, prUrls);
    if (!tags.isEmpty())
        json.insert("tags"_L1, toJsonArray(tags));
    if (!pushes.isEmpty())
        json.insert("pushes"_L1, toJsonArray(pushes));
    put(json, "wait_pr"_L1, waitPr);
    put(json, "background"_L1, background);
    put(json, "offers_archive"_L1, offersArchive);
    if (runningSubagents)
        json.insert("running_subagents"_L1, *runningSubagents);
    if (tokens)
        json.insert("tokens"_L1, tokens->toJson());
    if (cache)
        json.insert("cache"_L1, cache->toJson());
    put(json, "until"_L1, type == EventType::Seen ? seenUntil : until);
    put(json, "every_seconds"_L1, qint64(everySeconds));
    put(json, "summary"_L1, summary);
    put(json, "summary_source"_L1, toText(summarySource));
    if (progress)
        json.insert("progress"_L1, progress->toJson());
    if (!resumes.isEmpty())
        json.insert("resumes"_L1, ResumedReports::listToJson(resumes));
    put(json, "for_report"_L1, forReport);
    put(json, "own"_L1, isOwnPrompt);
    return json;
}

std::optional<Event> Event::fromJson(const QJsonObject &json, QString *error)
{
    const auto refuse = [error](const QString &why) {
        if (error)
            *error = why;
        return std::nullopt;
    };
    if (json.value("v"_L1).toInt() != protocolVersion())
        return refuse(u"v is not %1"_s.arg(protocolVersion()));

    Event event;
    const QString typeText = json.value("type"_L1).toString();
    const auto type = eventTypeFromText(typeText);
    if (!type)
        return refuse(u"unknown type \"%1\""_s.arg(cleanLine(typeText, kMaxWord)));
    event.type = *type;
    QString wrong;
    if (!readIdentity(json, "id"_L1, kMaxId, event.id, wrong) ||
        !readIdentity(json, "agent"_L1, kMaxWord, event.agent, wrong) ||
        !readIdentity(json, "machine"_L1, kMaxWord, event.machine, wrong) ||
        !readIdentity(json, "session_id"_L1, kMaxId, event.sessionId, wrong))
        return refuse(wrong);
    if (event.agent.contains(u':'))
        return refuse(u"agent holds a colon"_s);
    event.time = timeAt(json, "time"_L1);
    if (!isSet(event.time))
        return refuse(u"time is missing, or is not an RFC 3339 time"_s);

    event.agentVersion = text(json, "agent_version"_L1, kMaxWord);
    event.nativeEvent = text(json, "native_event"_L1, kMaxWord);
    event.origin = eventOriginFromText(json.value("origin"_L1).toString());
    event.confidence = confidenceFromText(json.value("confidence"_L1).toString());
    event.accountId = text(json, "account_id"_L1, kMaxWord);
    event.accountPlace = text(json, "account_place"_L1, kMaxPath);
    event.subagentId = text(json, "subagent_id"_L1, kMaxId);
    if (!event.subagentId.isEmpty())
        event.subagentEffort = text(json, "subagent_effort"_L1, kMaxWord);
    event.turnId = text(json, "turn_id"_L1, kMaxId);
    event.cwd = text(json, "cwd"_L1, kMaxPath);
    event.project = text(json, "project"_L1, kMaxRepoName);
    event.title = cleanLine(json.value("title"_L1).toString(), kMaxTitle);
    event.titleSource = titleSourceFromText(json.value("title_source"_L1).toString());
    if (event.title.isEmpty() || event.titleSource == TitleSource::None) {
        event.title.clear();
        event.titleSource = TitleSource::None;
    }
    if (json.value("capabilities"_L1).isObject())
        event.capabilities = Capabilities::fromJson(json.value("capabilities"_L1).toObject());
    event.agentData = json.value(event.agent).toObject();
    if (QJsonDocument(event.agentData).toJson(QJsonDocument::Compact).size() > kMaxAgentData)
        event.agentData = {};

    const auto is = [&event](auto... types) { return ((event.type == types) || ...); };
    if (is(EventType::TurnStart)) {
        event.forReport = json.value("for_report"_L1).toBool();
        event.isOwnPrompt = json.value("own"_L1).toBool();
    }
    if (is(EventType::SessionStart))
        event.source = text(json, "source"_L1, kMaxWord);
    if (is(EventType::SessionEnd, EventType::CiWaitEnd))
        event.reason = text(json, "reason"_L1, kMaxWord);
    if (is(EventType::SessionEnd))
        event.lastSeenAt = timeAt(json, "last_seen_at"_L1);
    if (is(EventType::SubagentStart, EventType::SubagentEnd))
        event.subagentType = text(json, "subagent_type"_L1, kMaxWord);
    if (is(EventType::InputRequired) ||
        (is(EventType::TurnEnd) && json.value("needs"_L1).isObject()))
        event.needs = Needs::fromJson(json.value("needs"_L1).toObject());
    if (is(EventType::TurnError, EventType::TurnEnd)) {
        const Failure failure = Failure::fromJson(json.value("failure"_L1).toObject());
        if (!failure.reason.isEmpty())
            event.failure = failure;
    }
    if (is(EventType::ToolStart, EventType::ToolEnd))
        event.tool = text(json, "tool"_L1, kMaxId);
    if (is(EventType::ToolStart)) {
        const std::chrono::milliseconds after(count(json, "worry_after_ms"_L1));
        if (after.count() > 0)
            event.worryAfter = std::clamp(after, kLeastWorryAfter, kMostWorryAfter);
    }
    if (is(EventType::TurnEnd)) {
        event.stopReason = text(json, "stop_reason"_L1, kMaxWord);
        event.background = json.value("background"_L1).toBool();
        event.offersArchive = json.value("offers_archive"_L1).toBool();
        if (const QJsonValue running = json.value("running_subagents"_L1); running.isDouble())
            event.runningSubagents = std::clamp(running.toInt(), 0, kMaxRunningSubagents);
    }
    if (is(EventType::TurnEnd, EventType::CiWaitEnd))
        event.waitPr = cleanWait(json.value("wait_pr"_L1).toString().trimmed());
    if (is(EventType::TurnEnd, EventType::SubagentEnd)) {
        const Tokens tokens = Tokens::fromJson(json.value("tokens"_L1).toObject());
        if (tokens != Tokens())
            event.tokens = tokens;
    }
    if (json.value("repos"_L1).isArray() && !is(EventType::SessionEnd)) {
        QList<Repo> repos = fromJsonArray<Repo>(json.value("repos"_L1).toArray());
        repos.removeIf([](const Repo &repo) { return repo.dir.isEmpty(); });
        if (repos.size() > kMaxRepos)
            repos.resize(kMaxRepos);
        event.repos = repos;
    }
    if (json.value("open"_L1).isObject())
        event.open = OpenLinks::fromJson(json.value("open"_L1).toObject());
    const bool isOwn = !is(EventType::Summary, EventType::ProgressReport, EventType::Details,
                           EventType::Seen, EventType::PullRequestLink, EventType::CiWaitEnd);
    if (isOwn && json.value("tasks"_L1).isArray())
        event.tasks = tasksFromJson(json.value("tasks"_L1).toArray());
    if (isOwn && json.value("unreadable"_L1).isArray()) {
        event.unreadable.emplace();
        const QStringList names = textsAt(json, "unreadable"_L1);
        for (const QString &name : names) {
            const QString clean = cleanName(name, kMaxWord);
            if (!clean.isEmpty() && event.unreadable->size() < kMaxUnreadable)
                event.unreadable->append(clean);
        }
    }
    if (is(EventType::ToolEnd, EventType::TurnStart))
        event.resumes = ResumedReports::listFromJson(json.value("resumes"_L1));
    if (is(EventType::ToolEnd, EventType::PullRequestLink)) {
        const QStringList urls = textsAt(json, "pr_urls"_L1);
        for (const QString &url : urls) {
            const auto parsed = PullRequestUrl::parse(url.trimmed());
            if (parsed && !event.prUrls.contains(parsed->url) && event.prUrls.size() < kMaxPrUrls)
                event.prUrls.append(parsed->url);
        }
        const QJsonArray tags = json.value("tags"_L1).toArray();
        for (const auto &value : tags) {
            auto tag = TagLink::fromJson(value.toObject());
            if (!tag)
                continue;
            tag->linkedAt = kNoTime; // the event's own time says it
            if (!event.tags.contains(*tag) && event.tags.size() < kMaxTags)
                event.tags.append(*tag);
        }
        const QJsonArray pushes = json.value("pushes"_L1).toArray();
        for (const auto &value : pushes) {
            auto push = BranchPush::fromJson(value.toObject());
            if (!push)
                continue;
            push->pushedAt = kNoTime;
            if (!event.pushes.contains(*push) && event.pushes.size() < kMaxPushes)
                event.pushes.append(*push);
        }
    }
    if (is(EventType::Summary)) {
        event.summary = cleanSummary(json.value("summary"_L1).toString());
        event.summarySource = summarySourceFromText(json.value("summary_source"_L1).toString());
        if (event.summary.isEmpty())
            return refuse(u"a summary needs its text"_s);
        if (event.summarySource == SummarySource::None)
            return refuse(u"summary_source is not \"auto\" or \"manual\""_s);
        event.everySeconds = reportSeconds(json, "every_seconds"_L1);
        if (event.everySeconds > 0)
            event.until = timeAt(json, "until"_L1);
    }
    if (is(EventType::ProgressReport)) {
        event.progress = Progress::fromJson(json.value("progress"_L1).toObject());
        if (!event.progress)
            return refuse(u"progress says nothing"_s);
    }
    if (is(EventType::Details)) {
        if (event.subagentId.isEmpty()) {
            event.cache = ContextCache::fromJson(json.value("cache"_L1).toObject());
        } else {
            event.subagentTask =
                cleanLine(json.value("subagent_task"_L1).toString(), kMaxSubagentTask);
            event.subagentParent = text(json, "subagent_parent"_L1, kMaxId);
        }
        if (!event.cache && event.subagentTask.isEmpty() && event.subagentParent.isEmpty())
            return refuse(u"details say nothing"_s);
    }
    if (is(EventType::Seen)) {
        event.seenUntil = timeAt(json, "until"_L1);
        if (!isSet(event.seenUntil))
            return refuse(u"until is missing, or is not an RFC 3339 time"_s);
        // It would hide what has not happened yet.
        if (event.seenUntil > event.time)
            return refuse(u"until is after the event itself"_s);
    }
    return event;
}

bool happenedBefore(const Event &a, const Event &b)
{
    if (a.time != b.time)
        return a.time < b.time;
    if (a.type != b.type)
        return placeInLife(a.type) < placeInLife(b.type);
    return a.id < b.id;
}

} // namespace highraven
