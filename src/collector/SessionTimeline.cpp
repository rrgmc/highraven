#include "collector/SessionTimeline.h"

#include "collector/StateRules.h"
#include "protocol/Json.h"
#include "protocol/PullRequestUrl.h"

#include <QJsonDocument>
#include <QRegularExpression>

#include <algorithm>
#include <iterator>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr qsizetype kMaxPulls = 50;  // the most recently linked
constexpr qsizetype kMaxTags = 5;    // the most recently pushed
constexpr qsizetype kMaxPushes = 10; // the same of branches
constexpr qsizetype kMaxPastTurns = 20;
constexpr qsizetype kMaxPastFinishes = 20;
// Of an agent that goes on by itself again and again. More than the finishes, as one that I have
// not seen must not go for those that come after it.
constexpr qsizetype kMaxNews = 200;
// An agent can tell of one compaction twice: as it begins, and as the session goes on after it.
constexpr auto kSameCompaction = 10min;
// Far more than any session has. One event has at most 4 KB of its agent's data, but each could
// bring other names; and an end that never comes leaves its subagent for an hour.
constexpr qsizetype kMaxAgentData = 16 * 1024; // of JSON
constexpr qsizetype kMaxSubagents = 1000;
constexpr qsizetype kMaxEarlyDetails = 100;
// The newest stay: more than are ever listed.
constexpr qsizetype kMaxEndedSubagents = 100;

// `before` with what the event says instead. It stays as it is when that would be too much.
QJsonObject withAgentData(const QJsonObject &before, const QJsonObject &said)
{
    QJsonObject data = before;
    for (auto it = said.begin(); it != said.end(); ++it)
        data.insert(it.key(), it.value());
    return QJsonDocument(data).toJson(QJsonDocument::Compact).size() <= kMaxAgentData ? data
                                                                                      : before;
}

// How a session started and why it ended are shown only when they are plain words, never free text.
QString plainWord(const QString &text)
{
    static const QRegularExpression pattern(u"^[a-z][a-z_]{0,23}\\z"_s);
    return pattern.match(text).hasMatch() ? text : QString();
}

// The context of the session's own agent was compacted, so it may have forgotten its list of tasks.
// A subagent keeps none.
bool isCompaction(const Event &event)
{
    return event.subagentId.isEmpty() && (event.type == EventType::ContextCompact ||
                                          (event.type == EventType::SessionStart &&
                                           event.source == QLatin1String(kSourceCompact)));
}

// Not one for a report, nor the agent's own.
bool isMyPrompt(const Event &event)
{
    return event.type == EventType::TurnStart && !event.forReport && !event.isOwnPrompt &&
           event.subagentId.isEmpty();
}

// Those of `after` that are done and were not in `before`, by their texts.
QStringList finishedSteps(const QList<Task> &before, const QList<Task> &after)
{
    QStringList done;
    for (const Task &task : before) {
        if (task.status == Task::Status::Completed)
            done.append(task.text);
    }
    QStringList finished;
    for (const Task &task : after) {
        if (task.status == Task::Status::Completed && !done.removeOne(task.text))
            finished.append(task.text);
    }
    return finished;
}

bool isNewProcess(const Event &event)
{
    return event.type == EventType::SessionStart &&
           (event.source == "startup"_L1 || event.source == "resume"_L1);
}

// What a turn's end or a question says, to know it when it comes again. Empty for anything else,
// and without a turn's ID, since nothing then tells the same one from a new one.
QString saying(const Event &event)
{
    if (event.turnId.isEmpty() ||
        (event.type != EventType::TurnEnd && event.type != EventType::InputRequired))
        return {};
    QJsonObject said{{"type"_L1, toText(event.type)}, {"turn"_L1, event.turnId}};
    put(said, "subagent"_L1, event.subagentId);
    put(said, "stop_reason"_L1, event.stopReason);
    put(said, "wait_pr"_L1, event.waitPr);
    put(said, "background"_L1, event.background);
    put(said, "offers_archive"_L1, event.offersArchive);
    if (event.runningSubagents)
        said.insert("running_subagents"_L1, *event.runningSubagents);
    if (event.needs)
        said.insert("needs"_L1, event.needs->toJson());
    if (event.failure)
        said.insert("failure"_L1, event.failure->toJson());
    return QString::fromUtf8(QJsonDocument(said).toJson(QJsonDocument::Compact));
}

// With Repo::firstSha, which stays as long as the session is at the same branch.
QList<Repo> withFirstShas(QList<Repo> repos, const QList<Repo> &before)
{
    for (Repo &repo : repos) {
        const auto known = std::ranges::find_if(before, [&repo](const Repo &old) {
            return old.repo == repo.repo && old.branch == repo.branch;
        });
        repo.firstSha = known == before.end() ? repo.headSha : known->firstSha;
    }
    return repos;
}

qint64 toSeconds(std::chrono::milliseconds duration)
{
    return std::chrono::duration_cast<std::chrono::seconds>(duration).count();
}

} // namespace

QJsonObject SessionTimeline::toBase() const
{
    QJsonArray subagents;
    for (auto it = m_subagents.cbegin(); it != m_subagents.cend(); ++it) {
        QJsonObject subagent = it->run.toJson();
        put(subagent, "last_at"_L1, it->lastAt);
        subagents.append(subagent);
    }
    // The end tells them apart.
    for (const SubagentRun &run : m_endedSubagents)
        subagents.append(run.toJson());
    if (m_unseenSubagents > 0) {
        subagents.append(
            QJsonObject{{"unseen"_L1, m_unseenSubagents}, {"last_at"_L1, timeToText(m_unseenAt)}});
    }
    QJsonObject session = m_session.toJson();
    QJsonObject base{{"session"_L1, session},
                     {"subagents"_L1, subagents},
                     {"last_id"_L1, m_last.id},
                     {"last_type"_L1, toText(m_last.type)},
                     {"last_time"_L1, timeToText(m_last.time)},
                     {"next_number"_L1, qint64(m_nextNumber)}};
    put(base, "asked"_L1, m_asked);
    put(base, "state_event_id"_L1, m_stateEventId);
    put(base, "ask_event_id"_L1, m_askEventId);
    put(base, "asked_at"_L1, m_askedAt);
    if (!m_stretches.empty())
        put(base, "stretch_from"_L1, m_stretches.back().from);
    QJsonArray calls;
    for (auto it = m_calls.cbegin(); it != m_calls.cend(); ++it) {
        QJsonObject call{{"event_id"_L1, it->eventId},
                         {"at"_L1, timeToText(it->at)},
                         {"worry_at"_L1, timeToText(it->worryAt)}};
        put(call, "subagent"_L1, it.key());
        put(call, "native_event"_L1, it->nativeEvent);
        put(call, "tool"_L1, it->tool);
        calls.append(call);
    }
    if (!calls.isEmpty())
        base.insert("calls"_L1, calls);
    if (m_held) {
        QJsonObject held{{"state"_L1, toText(m_held->state)},
                         {"since"_L1, timeToText(m_held->since)},
                         {"asked_at"_L1, timeToText(m_held->askedAt)}};
        put(held, "state_event_id"_L1, m_held->stateEventId);
        put(held, "ask_event_id"_L1, m_held->askEventId);
        put(held, "origin"_L1, toText(m_held->origin));
        put(held, "confidence"_L1, toText(m_held->confidence));
        held.insert("needs"_L1, m_held->needs.toJson());
        base.insert("held"_L1, held);
    }
    if (m_guessedFrom)
        base.insert("guessed_from"_L1, toText(*m_guessedFrom));
    put(base, "turn"_L1, m_turn);
    put(base, "turn_ended"_L1, m_turnEnded);
    put(base, "past_turns"_L1, m_pastTurns);
    put(base, "last_said"_L1, m_lastSaid);
    put(base, "turn_goes_on"_L1, m_turnGoesOn);
    put(base, "uncounted"_L1, m_isUncounted);
    put(base, "finished_at"_L1, m_finish.at);
    put(base, "finish_event_id"_L1, m_finish.eventId);
    QJsonArray finishes;
    for (const PastFinish &past : m_pastFinishes) {
        finishes.append(QJsonObject{{"at"_L1, timeToText(past.finish.at)},
                                    {"event_id"_L1, past.finish.eventId},
                                    {"until"_L1, timeToText(past.until)}});
    }
    if (!finishes.isEmpty())
        base.insert("past_finishes"_L1, finishes);
    QJsonArray news;
    for (const News &one : m_news) {
        QJsonObject json{{"at"_L1, timeToText(one.at)}};
        if (one.until)
            put(json, "until"_L1, *one.until);
        news.append(json);
    }
    if (!news.isEmpty())
        base.insert("news"_L1, news);
    put(base, "acted_at"_L1, m_actedAt);
    return base;
}

SessionTimeline SessionTimeline::fromBase(const QJsonObject &base)
{
    SessionTimeline timeline;
    timeline.m_session = Session::fromJson(base.value("session"_L1).toObject());
    // Worked out when it is asked for, and never kept.
    timeline.m_session.status = {};
    timeline.m_session.work.reset();
    timeline.m_asked = base.value("asked"_L1).toBool();
    timeline.m_stateEventId = base.value("state_event_id"_L1).toString();
    timeline.m_askEventId = base.value("ask_event_id"_L1).toString();
    timeline.m_askedAt = timeAt(base, "asked_at"_L1);
    if (!isSet(timeline.m_askedAt))
        timeline.m_askedAt = timeline.m_session.stateSince;
    timeline.m_last.id = base.value("last_id"_L1).toString();
    timeline.m_last.type =
        eventTypeFromText(base.value("last_type"_L1).toString()).value_or(EventType::ToolEnd);
    timeline.m_last.time = timeAt(base, "last_time"_L1);
    timeline.m_nextNumber = static_cast<quint32>(base.value("next_number"_L1).toInteger());
    const QJsonArray subagents = base.value("subagents"_L1).toArray();
    for (const auto &value : subagents) {
        const QJsonObject json = value.toObject();
        // Those whose start was not seen have no ID, and are counted together.
        if (const int unseen = json.value("unseen"_L1).toInt(); unseen > 0) {
            timeline.m_unseenSubagents = unseen;
            timeline.m_unseenAt = timeAt(json, "last_at"_L1);
            continue;
        }
        const SubagentRun run = SubagentRun::fromJson(json);
        if (isSet(run.endedAt))
            timeline.m_endedSubagents.append(run);
        else
            timeline.m_subagents.insert(run.id, {run, timeAt(json, "last_at"_L1)});
    }
    const QJsonArray calls = base.value("calls"_L1).toArray();
    for (const auto &value : calls) {
        const QJsonObject json = value.toObject();
        timeline.m_calls.insert(
            json.value("subagent"_L1).toString(),
            {json.value("event_id"_L1).toString(), json.value("native_event"_L1).toString(),
             json.value("tool"_L1).toString(), timeAt(json, "at"_L1), timeAt(json, "worry_at"_L1)});
    }
    if (const QJsonObject held = base.value("held"_L1).toObject(); !held.isEmpty()) {
        timeline.m_held =
            HeldQuestion{.state = sessionStateFromText(held.value("state"_L1).toString())
                                      .value_or(SessionState::NeedsInput),
                         .since = timeAt(held, "since"_L1),
                         .stateEventId = held.value("state_event_id"_L1).toString(),
                         .askEventId = held.value("ask_event_id"_L1).toString(),
                         .askedAt = timeAt(held, "asked_at"_L1),
                         .needs = Needs::fromJson(held.value("needs"_L1).toObject()),
                         .origin = eventOriginFromText(held.value("origin"_L1).toString()),
                         .confidence = confidenceFromText(held.value("confidence"_L1).toString())};
    }
    timeline.m_guessedFrom = sessionStateFromText(base.value("guessed_from"_L1).toString());
    timeline.m_turn = base.value("turn"_L1).toString();
    timeline.m_turnEnded = base.value("turn_ended"_L1).toBool();
    timeline.m_pastTurns = textsAt(base, "past_turns"_L1);
    timeline.m_lastSaid = base.value("last_said"_L1).toString();
    timeline.m_turnGoesOn = base.value("turn_goes_on"_L1).toBool();
    timeline.m_isUncounted = base.value("uncounted"_L1).toBool();
    timeline.m_finish = {timeAt(base, "finished_at"_L1),
                         base.value("finish_event_id"_L1).toString()};
    const QJsonArray finishes = base.value("past_finishes"_L1).toArray();
    for (const auto &value : finishes) {
        const QJsonObject json = value.toObject();
        timeline.m_pastFinishes.append(
            {{timeAt(json, "at"_L1), json.value("event_id"_L1).toString()},
             timeAt(json, "until"_L1)});
    }
    const QJsonArray news = base.value("news"_L1).toArray();
    for (const auto &value : news) {
        const QJsonObject json = value.toObject();
        const Time until = timeAt(json, "until"_L1);
        timeline.m_news.append(
            {timeAt(json, "at"_L1), isSet(until) ? std::optional(until) : std::nullopt});
    }
    timeline.m_actedAt = timeAt(base, "acted_at"_L1);
    if (const Time from = timeAt(base, "stretch_from"_L1); isSet(from))
        timeline.mark(from);
    return timeline;
}

bool SessionTimeline::isNext(const Event &event) const
{
    return !isSet(m_last.time) || (happenedBefore(m_last, event) && event.time >= m_derivedUntil);
}

bool SessionTimeline::isRepeat(const Event &event) const
{
    const QString said = saying(event);
    if (said.isEmpty())
        return false;
    // A subagent can ask for something long after the turn that started it.
    return said == m_lastSaid || (event.subagentId.isEmpty() && m_pastTurns.contains(event.turnId));
}

void SessionTimeline::apply(const Event &event, const Rules &rules)
{
    advance(event.time, rules);
    m_last.time = event.time;
    m_last.type = event.type;
    m_last.id = event.id;

    m_session.id = event.sessionKey();
    m_session.agent = event.agent;
    if (!isAside(event)) {
        if (isRepeat(event))
            return;
        if (leavesItOpen(event)) {
            Event open = event;
            open.needs = m_held->needs;
            open.origin = m_held->origin;
            open.confidence = m_held->confidence;
            act(open, rules);
            m_lastSaid = saying(event); // what a repeat of it says
        } else {
            act(event, rules);
        }
        return;
    }
    if (!isSet(m_session.startedAt) && event.type != EventType::CiWaitEnd)
        describe(event); // the session is not known yet from an event of its own
    if (event.type == EventType::Summary) {
        m_session.summary = event.summary;
        m_session.summaryAt = event.time;
        m_session.summarySource = event.summarySource;
        m_session.summaryEverySeconds = event.everySeconds;
        m_session.summaryUntil = event.until;
        m_session.summaryResumedAt = kNoTime;
        Entry &entry = add(event.time, ActivityKind::Summary);
        entry.summary = event.summary;
        entry.summarySource = event.summarySource;
    } else if (event.type == EventType::ProgressReport) {
        m_session.progress = event.progress; // not in the feed: one can come every few minutes
        m_session.progressAt = event.time;
        m_session.progressResumedAt = kNoTime;
    } else if (event.type == EventType::Details) {
        addDetails(event);
    } else if (event.type == EventType::PullRequestLink) {
        const Before known = before();
        link(event);
        addNews(event, known);
    } else if (!m_session.waitPr.isEmpty() &&
               (event.waitPr.isEmpty() || event.waitPr == m_session.waitPr)) {
        endCiWait(event.time, plainWord(event.reason));
    }
}

// The last report named no interval, as they paused then.
void SessionTimeline::resume(const ResumedReports &reports, Time at)
{
    if (reports.areSummaries && !m_session.summary.isEmpty()) {
        m_session.summaryEverySeconds = reports.everySeconds;
        m_session.summaryUntil = reports.until;
        m_session.summaryResumedAt = at;
    } else if (!reports.areSummaries && m_session.progress) {
        m_session.progress->everySeconds = reports.everySeconds;
        m_session.progress->until = reports.until;
        m_session.progressResumedAt = at;
    }
}

// An event of the session's own.
void SessionTimeline::act(const Event &event, const Rules &rules)
{
    const bool isFirst = !isSet(m_session.startedAt);
    const bool wasStuck = m_session.stuck;
    const SessionState previous = m_session.state;
    const bool wasGuessed = m_session.mayNeedInput();
    const std::optional<Needs> neededBefore = m_session.needs;
    const Time askedBefore = std::max(m_session.stateSince, m_askedAt);
    const Before known = before();
    bool isAskedAnew = false;

    rememberTurn(event);
    describe(event);
    if (event.capabilities)
        m_session.capabilities = event.capabilities;
    if (!event.agentVersion.isEmpty())
        m_session.agentVersion = event.agentVersion;
    if (!event.agentData.isEmpty())
        m_session.agentData = withAgentData(m_session.agentData, event.agentData);
    if (event.titleSource == TitleSource::Custom ||
        (event.titleSource == TitleSource::Prompt && m_session.title.isEmpty())) {
        m_session.title = event.title;
        m_session.titleSource = event.titleSource;
    }
    if (event.repos)
        m_session.repos = withFirstShas(*event.repos, m_session.repos);
    if (event.tokens)
        m_session.tokens = event.tokens;
    if (event.open)
        m_session.open = *event.open;
    if (event.tasks && !event.tasks->isEmpty() && *event.tasks == m_session.tasks) {
        if (!isOver(m_session.tasks))
            m_session.tasksConfirmedAt = event.time;
    } else if (event.tasks) {
        const bool isNewList =
            !event.tasks->isEmpty() && beginsAnew(m_session.tasks, *event.tasks);
        if (event.tasks->isEmpty())
            m_session.tasksSince = kNoTime;
        else if (isNewList)
            m_session.tasksSince = event.time; // one begun before it was kept gets none
        m_session.tasks = *event.tasks;
        m_session.tasksAt = event.time;
        m_session.tasksConfirmedAt = kNoTime;
        noteSteps(isNewList, event.time);
    }
    for (const ResumedReports &reports : event.resumes)
        resume(reports, event.time);
    if (isCompaction(event))
        m_session.compactedAt = event.time;
    // A turn moves the time all along, and its end says it anew.
    if (isCompaction(event) || (event.type == EventType::TurnStart && event.subagentId.isEmpty()))
        m_session.cache.reset();
    if (event.unreadable)
        m_session.unreadable = *event.unreadable;
    link(event);
    if (isFirst)
        m_session.startedAt = event.time;
    m_session.lastEventAt = event.time;
    // One for a report leaves the other report as new as it was, and what the session worked on.
    if (event.type == EventType::TurnStart && !event.forReport) {
        m_session.lastPromptAt = event.time;
        if (isMyPrompt(event))
            m_session.myPromptAt = event.time;
    }
    m_session.stuck = false;

    holdQuestion(event);
    follow(event, rules);
    watch(event, rules);
    const QString wait = ciWaitAfter(event, m_session.waitPr);
    if (wait != m_session.waitPr)
        m_session.waitSince = wait.isEmpty() ? kNoTime : event.time;
    m_session.waitPr = wait;
    m_session.background = hasOtherWorkAfter(event, m_session.background);
    m_session.stopReason = stopReasonAfter(event, m_session.stopReason);
    m_session.offersArchive = offersArchiveAfter(event, m_session.offersArchive);

    Situation before;
    if (!isFirst)
        before.state = previous;
    before.needs = m_session.needs;
    before.asked = m_asked;
    before.subagents = m_session.subagents;
    before.waitsOnCi = !wait.isEmpty();
    before.hasOtherWork = m_session.background;
    before.guessedFrom = m_guessedFrom;
    bool isAnnouncedNow = false;
    if (auto state = stateAfter(event, before)) {
        // The question had waited for long enough before the report.
        const bool isSameWait = asksTheSame(event);
        if (isSameWait && m_held->state == SessionState::NeedsInput)
            state = SessionState::NeedsInput;
        // A question that waited while work went on is still the one of its turn's end.
        const bool isQuestionDue =
            event.type == EventType::SubagentEnd && m_asked && *state == SessionState::NeedsInput;
        // What the agent says itself is another wait than the one that was only guessed.
        isAnnouncedNow = wasGuessed && *state == SessionState::NeedsInput &&
                         event.confidence != Confidence::Inferred;
        if (isFirst || *state != previous || isAnnouncedNow) {
            m_session.stateSince = event.time;
            if (!isQuestionDue)
                m_stateEventId = event.id;
        }
        m_guessedFrom.reset();
        m_session.state = *state;
        if (!isQuestionDue) {
            const bool asks = *state == SessionState::NeedsInput ||
                              (*state == SessionState::Background && asksMeanwhile(event));
            m_session.stateEvent = event.nativeEvent;
            m_session.stateOrigin = event.origin;
            m_session.stateConfidence = event.confidence;
            m_session.stateEventAt = event.lastSeenAt;
            const auto needs = asks ? event.needs : std::nullopt;
            const auto failure = *state == SessionState::Error ? event.failure : std::nullopt;
            // When a report begins, what the session asked is still open.
            const bool isHeld = m_held && event.type == EventType::TurnStart;
            if (!isHeld && (m_stateEventId == event.id || needs != m_session.needs ||
                            failure != m_session.failure)) {
                m_askEventId = event.id;
                m_askedAt = event.time;
                isAskedAnew = true;
            }
            m_session.needs = needs;
            m_session.failure = failure;
            m_asked = asks && isQuestion(event);
        }
        if (isSameWait) {
            if (*state == m_held->state)
                m_session.stateSince = m_held->since;
            m_stateEventId = m_held->stateEventId;
            m_askEventId = m_held->askEventId;
            m_askedAt = m_held->askedAt;
        }
    } else if (isFirst) {
        m_session.stateSince = event.time;
    }
    if (event.type == EventType::TurnEnd && event.subagentId.isEmpty())
        m_held.reset();
    m_session.stillAsks = m_held.has_value();
    if (isAskedAnew && m_session.state == SessionState::Error)
        m_news.append({event.time, std::nullopt});
    followTurn(event);
    noteMyPart(event, previous, wasGuessed, neededBefore, askedBefore);
    mark(event.time);
    m_stretches.back().lastEvent = event.time;

    if (event.type == EventType::SessionStart && event.source != QLatin1String(kSourceCompact)) {
        add(event.time, ActivityKind::Start).detail = plainWord(event.source);
    } else if (event.type == EventType::SessionEnd) {
        if (isFirst || previous != SessionState::Ended)
            add(event.time, ActivityKind::End).detail = plainWord(event.reason);
    } else if (isFirst || wasStuck || m_session.state != previous || isAnnouncedNow) {
        // A stuck spell has a visible end, also when the state is the same again.
        addStateEntry(event.time, previous);
        m_entries.back().isMyPrompt = isMyPrompt(event);
    }
    if (isAskedAnew)
        addNeed(event.time);
    addNews(event, known);
}

void SessionTimeline::describe(const Event &event)
{
    m_session.machine = event.machine;
    if (!event.accountId.isEmpty()) {
        m_session.accountId = event.accountId;
        m_session.accountPlace = event.accountPlace;
    }
    if (!event.project.isEmpty())
        m_session.project = event.project;
    if (!event.cwd.isEmpty())
        m_session.cwd = event.cwd;
}

void SessionTimeline::link(const Event &event)
{
    for (const QString &url : event.prUrls) {
        const auto parsed = PullRequestUrl::parse(url);
        if (!parsed)
            continue;
        m_session.pulls.removeIf([&url](const PullLink &pull) { return pull.url == url; });
        m_session.pulls.prepend({parsed->url, parsed->repo, parsed->number, event.time});
    }
    if (m_session.pulls.size() > kMaxPulls)
        m_session.pulls.resize(kMaxPulls);
    // The first that an event names stays first.
    for (auto it = event.tags.crbegin(); it != event.tags.crend(); ++it) {
        const TagLink &tag = *it;
        m_session.tags.removeIf([&tag](const TagLink &known) {
            return known.repo == tag.repo && known.name == tag.name;
        });
        m_session.tags.prepend({tag.repo, tag.name, event.time});
    }
    if (m_session.tags.size() > kMaxTags)
        m_session.tags.resize(kMaxTags);
    for (auto it = event.pushes.crbegin(); it != event.pushes.crend(); ++it) {
        const BranchPush &push = *it;
        m_session.pushes.removeIf([&push](const BranchPush &known) {
            return known.repo == push.repo && known.branch == push.branch;
        });
        m_session.pushes.prepend({push.repo, push.branch, push.sha, event.time});
    }
    if (m_session.pushes.size() > kMaxPushes)
        m_session.pushes.resize(kMaxPushes);
}

void SessionTimeline::follow(const Event &event, const Rules &rules)
{
    // Its end was lost: a crash, or an interrupt. Otherwise it would keep its session in the
    // background at the end of every later turn.
    if (rules.subagentQuiet > 0ms) {
        m_subagents.removeIf(
            [&](const auto &it) { return event.time - it.value().lastAt > rules.subagentQuiet; });
        if (event.time - m_unseenAt > rules.subagentQuiet)
            m_unseenSubagents = 0;
    }
    m_endedSubagents.removeIf([&event](const SubagentRun &run) {
        return event.time - run.endedAt > kEndedSubagentStays;
    });
    if (event.type == EventType::SessionEnd || isNewProcess(event)) {
        m_subagents.clear();
        m_endedSubagents.clear();
        m_earlyDetails.clear();
        m_unseenSubagents = 0;
    } else if (!event.subagentId.isEmpty()) {
        const bool hasRoom = m_subagents.size() < kMaxSubagents;
        const auto it = m_subagents.find(event.subagentId);
        if (it != m_subagents.end()) {
            if (!event.subagentEffort.isEmpty())
                it->run.effort = event.subagentEffort;
            if (!event.subagentType.isEmpty())
                it->run.type = event.subagentType;
            it->lastAt = event.time;
            if (event.type == EventType::SubagentEnd) {
                it->run.endedAt = event.time;
                m_endedSubagents.append(it->run);
                if (m_endedSubagents.size() > kMaxEndedSubagents)
                    m_endedSubagents.removeFirst();
                m_subagents.erase(it);
            }
        } else if (event.type == EventType::SubagentStart) {
            if (hasRoom)
                open(event, event.time);
        } else if (m_unseenSubagents > 0) {
            // One of those whose start was not seen: it ends, or now it is known.
            --m_unseenSubagents;
            if (event.type != EventType::SubagentEnd && hasRoom)
                open(event, kNoTime);
        }
    } else if (event.type == EventType::TurnStart) {
        m_unseenSubagents = 0; // a new turn: what the agent says at its end counts
    } else if (event.type == EventType::TurnEnd && event.runningSubagents) {
        count(*event.runningSubagents, event.time);
    }
    m_session.subagents = static_cast<int>(m_subagents.size()) + m_unseenSubagents;
    listSubagents();
}

// A subagent runs, for the first time or again: the session can send one that ended more work, and
// its details are not said a second time.
void SessionTimeline::open(const Event &event, Time startedAt)
{
    SubagentRun run = m_earlyDetails.take(event.subagentId);
    const auto ended = std::ranges::find(m_endedSubagents, event.subagentId, &SubagentRun::id);
    if (ended != m_endedSubagents.end()) {
        if (run.task.isEmpty() && run.parentId.isEmpty())
            run = *ended;
        m_endedSubagents.erase(ended);
    }
    run.id = event.subagentId;
    if (!event.subagentType.isEmpty())
        run.type = event.subagentType;
    if (!event.subagentEffort.isEmpty())
        run.effort = event.subagentEffort;
    run.startedAt = startedAt;
    run.endedAt = kNoTime;
    m_subagents.insert(run.id, {run, event.time});
}

// Those that run come before those that ended, when there are too many for all of them.
void SessionTimeline::listSubagents()
{
    const auto isOlder = [](const SubagentRun &a, const SubagentRun &b) {
        return a.startedAt != b.startedAt ? a.startedAt < b.startedAt : a.id < b.id;
    };
    QList<SubagentRun> runs;
    for (const Subagent &one : std::as_const(m_subagents))
        runs.append(one.run);
    std::ranges::sort(runs, isOlder);
    if (runs.size() > kMaxSubagentRuns)
        runs.resize(kMaxSubagentRuns);
    for (auto it = m_endedSubagents.crbegin();
         it != m_endedSubagents.crend() && runs.size() < kMaxSubagentRuns; ++it)
        runs.append(*it);
    std::ranges::sort(runs, isOlder);
    m_session.subagentRuns = runs;
}

void SessionTimeline::addDetails(const Event &event)
{
    if (event.subagentId.isEmpty()) {
        m_session.cache = event.cache;
        return;
    }
    const auto running = m_subagents.find(event.subagentId);
    const auto ended = std::ranges::find(m_endedSubagents, event.subagentId, &SubagentRun::id);
    SubagentRun *run = running != m_subagents.end()      ? &running->run
                       : ended != m_endedSubagents.end() ? &*ended
                                                         : nullptr;
    if (!run) {
        if (m_earlyDetails.size() >= kMaxEarlyDetails)
            return;
        run = &m_earlyDetails[event.subagentId];
    }
    run->task = event.subagentTask;
    run->parentId = event.subagentParent;
    listSubagents();
}

// The agent says at the end of its turn how many subagents run: what is known here is corrected.
void SessionTimeline::count(int running, Time time)
{
    // Their ends were lost: those that were silent the longest go first.
    while (m_subagents.size() > running) {
        const auto silent = std::min_element(
            m_subagents.begin(), m_subagents.end(),
            [](const Subagent &a, const Subagent &b) { return a.lastAt < b.lastAt; });
        m_subagents.erase(silent);
    }
    // Those whose start was not seen.
    m_unseenSubagents = running - static_cast<int>(m_subagents.size());
    m_unseenAt = time;
}

// Which tools may be waiting for my approval: only where the agent says that it cannot announce
// one.
void SessionTimeline::watch(const Event &event, const Rules &rules)
{
    const bool isGuessed =
        m_session.capabilities && m_session.capabilities->approval == Capabilities::Wait::Inferred;
    if (!isGuessed || rules.silentTool <= 0ms || event.type == EventType::SessionEnd ||
        isNewProcess(event)) {
        m_calls.clear();
        return;
    }
    // Each is cleared by the one that began it, so that a subagent at work does not hide that
    // another one waits. One that is never heard of again goes with its subagent.
    m_calls.removeIf([&](const auto &it) {
        return speaksFor(event, it.key()) ||
               (rules.subagentQuiet > 0ms && event.time - it.value().at > rules.subagentQuiet);
    });
    if (event.type == EventType::ToolStart && m_calls.size() < kMaxSubagents) {
        const auto limit = event.worryAfter > 0ms ? event.worryAfter : rules.silentTool;
        m_calls.insert(event.subagentId,
                       {event.id, event.nativeEvent, event.tool, event.time, event.time + limit});
    }
}

void SessionTimeline::rememberTurn(const Event &event)
{
    m_lastSaid = saying(event);
    if (event.turnId.isEmpty() || !event.subagentId.isEmpty())
        return;
    if (event.turnId != m_turn) {
        m_pastTurns.removeAll(event.turnId); // it goes on after all
        if (m_turnEnded)
            m_pastTurns.append(m_turn);
        if (m_pastTurns.size() > kMaxPastTurns)
            m_pastTurns.removeFirst();
        m_turn = event.turnId;
        m_turnEnded = false;
    }
    if (event.type == EventType::TurnEnd || event.type == EventType::TurnError)
        m_turnEnded = true;
}

void SessionTimeline::holdQuestion(const Event &event)
{
    if (!event.subagentId.isEmpty())
        return;
    switch (event.type) {
    case EventType::TurnStart:
        if (!event.forReport) {
            m_held.reset();
        } else if (m_asked && m_session.needs) {
            m_held = HeldQuestion{.state = m_session.state,
                                  .since = m_session.stateSince,
                                  .stateEventId = m_stateEventId,
                                  .askEventId = m_askEventId,
                                  .askedAt = m_askedAt,
                                  .needs = *m_session.needs,
                                  .origin = m_session.stateOrigin,
                                  .confidence = m_session.stateConfidence};
        }
        break;
    case EventType::TurnError:
    case EventType::SessionEnd:
        m_held.reset();
        break;
    case EventType::SessionStart:
        if (!isCompaction(event))
            m_held.reset();
        break;
    default:
        break;
    }
}

bool SessionTimeline::asksTheSame(const Event &event) const
{
    // Without its words nobody knows whether it is the same.
    return m_held && event.type == EventType::TurnEnd && event.subagentId.isEmpty() &&
           event.needs && !event.needs->message.isEmpty() &&
           event.needs->message == m_held->needs.message &&
           event.needs->reason == m_held->needs.reason;
}

bool SessionTimeline::leavesItOpen(const Event &event) const
{
    if (!m_held || event.type != EventType::TurnEnd || !event.subagentId.isEmpty() || event.needs ||
        event.offersArchive || event.stopReason == "error"_L1)
        return false;
    // Only one that a turn ended with. An approval and a subagent's question have events of their
    // own, which may have been missed.
    const Needs &needs = m_held->needs;
    return needs.reason == "question"_L1 && !needs.message.isEmpty() && needs.tool.isEmpty() &&
           needs.subagentId.isEmpty();
}

void SessionTimeline::followTurn(const Event &event)
{
    if (event.type == EventType::TurnStart && event.subagentId.isEmpty())
        m_isUncounted = event.forReport;
    if (isBrokenOff(event)) {
        // A report that is broken off leaves what an earlier turn has in the background.
        if (!m_isUncounted || m_session.state != SessionState::Background)
            m_turnGoesOn = false;
        m_isUncounted = true;
    }
    switch (m_session.state) {
    case SessionState::Working:
    case SessionState::Background:
    case SessionState::NeedsInput:
    case SessionState::Error:
        // The last turn stays finished while the session only reports on it.
        if (!m_isUncounted) {
            m_turnGoesOn = true;
            if (isSet(m_finish.at)) {
                m_news.append({m_finish.at, event.time});
                m_pastFinishes.append({std::exchange(m_finish, {}), event.time});
            }
            if (m_pastFinishes.size() > kMaxPastFinishes)
                m_pastFinishes.removeFirst();
        }
        break;
    case SessionState::Finished:
    case SessionState::Ended:
        nothingGoesOn(event.time, event.id);
        break;
    case SessionState::Idle: // a new process: what went on in the one before never finished
        m_turnGoesOn = false;
        m_isUncounted = false;
        break;
    case SessionState::Unknown:
        break;
    }
}

void SessionTimeline::nothingGoesOn(Time time, const QString &eventId)
{
    if (m_turnGoesOn)
        m_finish = {time, eventId};
    m_turnGoesOn = false;
    m_isUncounted = false;
}

void SessionTimeline::noteMyPart(const Event &event, SessionState before, bool wasGuessed,
                                 const std::optional<Needs> &needs, Time askedAt)
{
    if (isMyPrompt(event) || isBrokenOff(event)) {
        m_actedAt = std::max(m_actedAt, event.time);
    } else if (event.type == EventType::ToolEnd && before == SessionState::NeedsInput &&
               m_session.state != before && !wasGuessed && needs && !needs->tool.isEmpty() &&
               needs->tool == event.tool && needs->subagentId == event.subagentId) {
        // The tool that it asked me about has run, so I answered. Not known is when, so only what
        // was there with the question is seen.
        m_actedAt = std::max(m_actedAt, askedAt);
    }
    m_news.removeIf([this](const News &news) { return news.at <= m_actedAt; });
    while (m_news.size() > kMaxNews)
        m_news.removeFirst();
}

template <typename Visit>
void SessionTimeline::visitNews(Time seen, std::chrono::milliseconds held, const Visit &visit) const
{
    const Time known = std::max(seen, m_actedAt);
    const auto add = [&](Time at, Time shownFrom) {
        if (at > known)
            visit(at, shownFrom);
    };
    for (const News &news : m_news) {
        if (!news.until)
            add(news.at, news.at);
        else if (*news.until - news.at >= held)
            add(news.at, news.at + held);
    }
    // Also while the session only reports on that turn.
    if (isSet(m_finish.at))
        add(m_finish.at, m_finish.at + held);
    const auto addWait = [&](Time since, Time askedAt) {
        add(since, since);
        if (askedAt > since) // another question, which can be new when the first is not
            add(askedAt, askedAt);
    };
    if (m_session.state == SessionState::NeedsInput)
        addWait(m_session.stateSince, m_askedAt);
    else if (m_held && m_held->state == SessionState::NeedsInput) // it reports, and still asks
        addWait(m_held->since, m_held->askedAt);
}

Time SessionTimeline::newsSince(Time seen, Time now, std::chrono::milliseconds held,
                                std::chrono::milliseconds limit) const
{
    Time oldest{};
    visitNews(seen, held, [&](Time at, Time shownFrom) {
        // What is not held is news at once, also by a clock that is ahead.
        const bool isHeld = shownFrom > at && now < shownFrom;
        const bool isOver = limit > 0ms && now - shownFrom >= limit;
        if (!isHeld && !isOver && (!isSet(oldest) || at < oldest))
            oldest = at;
    });
    return oldest;
}

Time SessionTimeline::nextNews(Time seen, Time now, std::chrono::milliseconds held,
                               std::chrono::milliseconds limit) const
{
    Time next{};
    const auto add = [&](Time due) {
        if (due > now && (!isSet(next) || due < next))
            next = due;
    };
    visitNews(seen, held, [&](Time at, Time shownFrom) {
        if (shownFrom > at)
            add(shownFrom);
        if (limit > 0ms)
            add(shownFrom + limit);
    });
    return next;
}

std::optional<SessionTimeline::Finish> SessionTimeline::finish() const
{
    const bool rests = m_session.state == SessionState::Finished ||
                       m_session.state == SessionState::Ended ||
                       m_session.state == SessionState::Idle;
    return rests && isSet(m_finish.at) ? std::optional(m_finish) : std::nullopt;
}

std::optional<SessionTimeline::Finish>
SessionTimeline::pastFinish(Time known, std::chrono::milliseconds held) const
{
    const auto found = std::ranges::find_if(m_pastFinishes, [&](const PastFinish &past) {
        return past.finish.at > known && past.until - past.finish.at >= held;
    });
    return found == m_pastFinishes.end() ? std::nullopt : std::optional(found->finish);
}

Time SessionTimeline::nextGuess() const
{
    // Elsewhere nothing runs, or I am needed already. Then it counts once that is over.
    if (m_session.state != SessionState::Working && m_session.state != SessionState::Background)
        return kNoTime;
    Time next{};
    for (const Call &call : m_calls) {
        const Time at = std::max(call.worryAt, m_session.lastEventAt);
        if (!isSet(next) || at < next)
            next = at;
    }
    return next;
}

// The one that was silent the longest, when several are due at once.
void SessionTimeline::guessAWait(Time time)
{
    const auto silent =
        std::min_element(m_calls.begin(), m_calls.end(),
                         [](const Call &a, const Call &b) { return a.worryAt < b.worryAt; });
    const SessionState previous = m_session.state;
    m_guessedFrom = previous;
    m_session.state = SessionState::NeedsInput;
    m_session.stateSince = time;
    m_session.stateEvent = silent->nativeEvent;
    m_session.stateOrigin = EventOrigin::Timer;
    m_session.stateConfidence = Confidence::Inferred;
    m_session.stateEventAt = silent->at;
    m_session.needs = Needs{u"approval"_s, {}, silent->tool, silent.key()};
    m_session.stuck = false;
    m_asked = false;
    m_stateEventId = silent->eventId;
    m_askEventId = silent->eventId;
    m_askedAt = silent->at;
    m_calls.erase(silent); // once for each
    mark(time);
    addStateEntry(time, previous);
    addNeed(time);
}

bool SessionTimeline::advance(Time now, const Rules &rules)
{
    bool changed = false;
    while (true) {
        Time stuckAt{};
        if (const auto limit = stuckLimit(rules); limit > 0ms && !m_session.stuck)
            stuckAt = m_session.lastEventAt + limit;
        Time waitEndsAt{};
        if (!m_session.waitPr.isEmpty() && rules.ciWait > 0ms)
            waitEndsAt = m_session.waitSince + rules.ciWait;

        const Time guessAt = nextGuess();

        // The earliest comes first.
        Time next{};
        for (const Time at : {waitEndsAt, guessAt, stuckAt}) {
            if (isSet(at) && at <= now && (!isSet(next) || at < next))
                next = at;
        }
        if (!isSet(next))
            return changed;
        changed = true;
        m_derivedUntil = std::max(m_derivedUntil, next);
        if (next == waitEndsAt) {
            endCiWait(waitEndsAt, u"cap"_s);
        } else if (next == guessAt) {
            guessAWait(guessAt);
        } else if (m_session.asksMeanwhile()) {
            dueQuestion(stuckAt); // nobody knows whether the work will ever end
        } else if (isOnlyOwnTasks()) {
            quietTasks(stuckAt); // nor whether it waits on me: it wakes up by itself
        } else {
            m_session.stuck = true;
            add(stuckAt, ActivityKind::Stuck);
            mark(stuckAt);
        }
    }
}

void SessionTimeline::dueQuestion(Time time)
{
    m_session.state = SessionState::NeedsInput;
    m_session.stateSince = time;
    mark(time);
    addStateEntry(time, SessionState::Background);
}

void SessionTimeline::quietTasks(Time time)
{
    m_session.background = false;
    // A wait on CI goes on with its own limit.
    if (m_session.waitPr.isEmpty()) {
        m_session.state = SessionState::Finished;
        m_session.stateSince = time;
        m_session.stateEvent.clear();
        m_session.stateOrigin = EventOrigin::NotSaid;
        m_session.stateConfidence = Confidence::NotSaid;
        nothingGoesOn(time, m_stateEventId);
        m_stateEventId.clear();
    }
    mark(time);
    addStateEntry(time, SessionState::Background);
    m_entries.back().detail = u"quiet"_s;
}

void SessionTimeline::endCiWait(Time time, const QString &reason)
{
    m_session.waitPr.clear();
    m_session.waitSince = kNoTime;
    if (m_session.state != SessionState::Background || worksInBackground())
        return;
    if (m_session.asksMeanwhile()) {
        dueQuestion(time);
        m_entries.back().detail = reason;
        return;
    }
    m_session.state = SessionState::Finished;
    m_session.stateSince = time;
    m_session.stateEvent.clear();
    m_session.stateOrigin = EventOrigin::NotSaid;
    m_session.stateConfidence = Confidence::NotSaid;
    nothingGoesOn(time, m_stateEventId);
    m_stateEventId.clear();
    mark(time);
    addStateEntry(time, SessionState::Background);
    m_entries.back().detail = reason;
}

// How long the session may be silent in its state. One that waits only on CI is silent by nature.
Rules::Duration SessionTimeline::stuckLimit(const Rules &rules) const
{
    if (m_session.state == SessionState::Working)
        return rules.stuck;
    if (m_session.state != SessionState::Background || !worksInBackground())
        return 0ms;
    // A question waits for me meanwhile, so the shorter limit counts.
    if (m_session.asksMeanwhile() && rules.stuck > 0ms)
        return std::min(rules.stuck, rules.backgroundStuck);
    return rules.backgroundStuck;
}

SessionTimeline::Entry &SessionTimeline::add(Time time, ActivityKind kind)
{
    Entry entry{};
    entry.number = m_nextNumber++;
    entry.time = time;
    entry.kind = kind;
    entry.state = m_session.state;
    entry.asOf = statusThen(m_session);
    entry.isInferred = m_session.mayNeedInput();
    return m_entries.emplace_back(std::move(entry));
}

void SessionTimeline::addStateEntry(Time time, SessionState from)
{
    Entry &entry = add(time, ActivityKind::State);
    entry.from = from;
    if (m_session.state == SessionState::Background) {
        entry.subagents = m_session.subagents;
        entry.waitPr = m_session.waitPr;
        entry.background = m_session.background;
    }
}

void SessionTimeline::addNeed(Time time)
{
    if (!m_session.needs && !m_session.failure)
        return;
    Entry &entry = add(time, ActivityKind::Need);
    if (const auto &needs = m_session.needs) {
        entry.question = needs->message;
        entry.reason = needs->reason;
        entry.tool = needs->tool;
    }
    entry.failure = m_session.failure;
}

SessionTimeline::Before SessionTimeline::before() const
{
    return {m_session.pulls, m_session.tags, m_session.tasks, m_session.compactedAt};
}

void SessionTimeline::addNews(const Event &event, const Before &before)
{
    if (isCompaction(event) && (event.type == EventType::ContextCompact ||
                                event.time - before.compactedAt > kSameCompaction))
        add(event.time, ActivityKind::Compact);
    if (event.tasks) {
        if (const QStringList steps = finishedSteps(before.tasks, m_session.tasks);
            !steps.isEmpty())
            add(event.time, ActivityKind::Steps).steps = steps;
    }
    if (!event.prUrls.isEmpty()) {
        for (const PullLink &pull : std::as_const(m_session.pulls)) {
            if (event.prUrls.contains(pull.url) &&
                std::ranges::find(before.pulls, pull.url, &PullLink::url) == before.pulls.end())
                add(event.time, ActivityKind::Pull).pull = pull.url;
        }
    }
    for (const TagLink &tag : event.tags) {
        const bool isKnown = std::ranges::any_of(before.tags, [&tag](const TagLink &known) {
            return known.repo == tag.repo && known.name == tag.name;
        });
        if (isKnown)
            continue;
        Entry &entry = add(event.time, ActivityKind::Tag);
        entry.repo = tag.repo;
        entry.tag = tag.name;
    }
}

SessionTimeline::Spent SessionTimeline::spent() const
{
    switch (m_session.state) {
    case SessionState::Ended:
        return Spent::Nowhere;
    case SessionState::NeedsInput:
    case SessionState::Error:
        return Spent::Waiting;
    case SessionState::Working:
        return m_session.stuck ? Spent::Idle : Spent::Working;
    case SessionState::Background:
        return m_session.stuck || !worksInBackground() ? Spent::Idle : Spent::Background;
    case SessionState::Finished: // a finished turn asked nothing
    case SessionState::Idle:
    case SessionState::Unknown:
        break;
    }
    return Spent::Idle;
}

// Begins a new stretch when something that it holds has changed.
void SessionTimeline::mark(Time time)
{
    const Stretch next{
        time,   m_session.lastEventAt, m_session.state, statusThen(m_session), m_session.stuck,
        spent()};
    if (!m_stretches.empty()) {
        Stretch &last = m_stretches.back();
        if (last.state == next.state && last.status == next.status && last.stuck == next.stuck &&
            last.spent == next.spent)
            return;
        if (last.from == time) {
            last = next;
            return;
        }
    }
    m_stretches.push_back(next);
}

void SessionTimeline::trim(Time cut)
{
    const auto kept = std::find_if(m_entries.begin(), m_entries.end(),
                                   [cut](const Entry &entry) { return entry.time >= cut; });
    m_entries.erase(m_entries.begin(), kept);
    auto first = m_stretches.begin();
    while (first != m_stretches.end() && first + 1 != m_stretches.end() && (first + 1)->from <= cut)
        ++first;
    m_stretches.erase(m_stretches.begin(), first);
    if (!m_stretches.empty())
        m_stretches.front().from = std::max(m_stretches.front().from, cut);
    std::erase_if(m_pastSteps, [cut](const PastStep &step) { return step.listEndedAt < cut; });
    // What the list took is known only from the cut on.
    if (m_session.tasksSince < cut)
        m_steps.clear();
}

WorkTimes SessionTimeline::timesIn(Time from, Time to) const
{
    std::chrono::milliseconds working{0};
    std::chrono::milliseconds background{0};
    std::chrono::milliseconds waiting{0};
    std::chrono::milliseconds idle{0};
    // From the one that goes on at `from`: a history asks for each of its days.
    auto first =
        std::upper_bound(m_stretches.begin(), m_stretches.end(), from,
                         [](Time time, const Stretch &stretch) { return time < stretch.from; });
    if (first != m_stretches.begin())
        --first;
    for (auto it = first; it != m_stretches.end() && it->from < to; ++it) {
        const auto next = it + 1;
        const Time begin = std::max(it->from, from);
        const Time end = next == m_stretches.end() ? to : std::min(next->from, to);
        if (end <= begin)
            continue;
        switch (it->spent) {
        case Spent::Working:
            working += end - begin;
            break;
        case Spent::Background:
            background += end - begin;
            break;
        case Spent::Waiting:
            waiting += end - begin;
            break;
        case Spent::Idle:
            idle += end - begin;
            break;
        case Spent::Nowhere:
            break;
        }
    }
    return {toSeconds(working + background), toSeconds(waiting), toSeconds(idle),
            toSeconds(background)};
}

qint64 SessionTimeline::countedIn(Time from, Time to, const HoursCount &count) const
{
    std::chrono::milliseconds counted{0};
    Time waitBegan{}; // of the wait that goes on, which may have begun before `from`
    for (auto it = m_stretches.begin(); it != m_stretches.end() && it->from < to; ++it) {
        if (it->spent == Spent::Waiting &&
            (it == m_stretches.begin() || std::prev(it)->spent != Spent::Waiting))
            waitBegan = it->from;
        const auto next = it + 1;
        const Time begin = std::max(it->from, from);
        Time end = next == m_stretches.end() ? to : std::min(next->from, to);
        switch (it->spent) {
        case Spent::Working:
            break;
        case Spent::Background:
            if (!count.background)
                continue;
            break;
        case Spent::Waiting:
            if (!count.waiting)
                continue;
            // A question left overnight would add the night.
            if (count.longestWait.count() > 0)
                end = std::min(end, waitBegan + count.longestWait);
            break;
        case Spent::Idle:
        case Spent::Nowhere:
            continue;
        }
        if (end > begin)
            counted += end - begin;
    }
    return toSeconds(counted);
}

void SessionTimeline::noteSteps(bool isNewList, Time time)
{
    if (isNewList || m_session.tasks.isEmpty())
        m_steps.clear();
    else if (m_steps.empty())
        return;
    const int left = stepsLeft(m_session.tasks);
    const qint64 worked = timesIn(m_session.tasksSince, time).worked;
    if (left == 0) {
        for (size_t i = 0; i < m_steps.size(); ++i) {
            const StepStart &step = m_steps.at(i);
            const qint64 end = i + 1 < m_steps.size() ? m_steps.at(i + 1).before : worked;
            m_pastSteps.push_back(
                {time, step.left, step.before, end - step.before, worked - step.before});
        }
        m_steps.clear();
        return;
    }
    // Another word for a step, or one more of them, begins none.
    const int done = completedTasks(m_session.tasks);
    if (m_steps.empty() || m_steps.back().done != done)
        m_steps.push_back({done, left, worked});
}

TasksRest SessionTimeline::tasksRest() const
{
    if (m_session.tasks.isEmpty() || !isSet(m_session.tasksSince))
        return {};
    const auto rests = [](const Stretch &stretch) {
        return stretch.spent != Spent::Working && stretch.spent != Spent::Background;
    };
    // The rest that goes on: several stretches when a finished turn became idle.
    auto open = m_stretches.end();
    while (open != m_stretches.begin() && rests(*std::prev(open)))
        --open;

    const Time from = m_session.tasksSince;
    const Time done = m_session.stepsDoneAt();
    std::chrono::milliseconds before{0};
    std::chrono::milliseconds after{0};
    for (auto it = m_stretches.begin(); it != m_stretches.end(); ++it) {
        if (!rests(*it))
            continue;
        // The one that goes on is over for the finished steps alone.
        const bool isOpen = it >= open;
        const auto next = it + 1;
        const Time end = next == m_stretches.end() ? std::max(it->from, done) : next->from;
        before += std::max(0ms, std::min(end, done) - std::max(it->from, from));
        if (!isOpen)
            after += std::max(0ms, end - std::max(it->from, std::max(from, done)));
    }
    return {toSeconds(before), toSeconds(after), open == m_stretches.end() ? kNoTime : open->from};
}

std::vector<SessionTimeline::Span>
SessionTimeline::activeSpans(Time now, std::chrono::milliseconds quiet) const
{
    std::vector<Span> spans;
    for (auto it = m_stretches.begin(); it != m_stretches.end(); ++it) {
        const auto next = it + 1;
        const Time end = std::min(next == m_stretches.end() ? now : next->from, now);
        const Time to = std::min(end, it->lastEvent + quiet);
        if (it->spent != Spent::Nowhere && it->from < to)
            spans.push_back({it->from, to});
    }
    return spans;
}

std::optional<SessionTimeline::Moment> SessionTimeline::momentBefore(Time time) const
{
    const auto after = std::find_if(m_stretches.rbegin(), m_stretches.rend(),
                                    [time](const Stretch &stretch) { return stretch.from < time; });
    if (after == m_stretches.rend())
        return std::nullopt;
    return Moment{after->state, after->status, after->stuck, after->lastEvent,
                  after == m_stretches.rbegin()};
}

Time SessionTimeline::firstKnown() const
{
    Time first{};
    if (!m_stretches.empty())
        first = m_stretches.front().from;
    if (!m_entries.empty() && (!isSet(first) || m_entries.front().time < first))
        first = m_entries.front().time;
    return first;
}

} // namespace highraven
