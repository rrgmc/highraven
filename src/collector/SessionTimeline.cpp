#include "collector/SessionTimeline.h"

#include "collector/StateRules.h"
#include "protocol/Json.h"
#include "protocol/PullRequestUrl.h"

#include <QRegularExpression>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr qsizetype kMaxPulls = 50; // the most recently linked

// How a session started and why it ended are shown only when they are plain words, never free text.
QString plainWord(const QString &text)
{
    static const QRegularExpression pattern(u"^[a-z][a-z_]{0,23}\\z"_s);
    return pattern.match(text).hasMatch() ? text : QString();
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
        subagents.append(QJsonObject{{"id"_L1, it.key()},
                                     {"type"_L1, it->type},
                                     {"started_at"_L1, timeToText(it->startedAt)},
                                     {"last_at"_L1, timeToText(it->lastAt)}});
    }
    QJsonObject base{{"session"_L1, m_session.toJson()},
                     {"subagents"_L1, subagents},
                     {"last_id"_L1, m_last.id},
                     {"last_type"_L1, toText(m_last.type)},
                     {"last_time"_L1, timeToText(m_last.time)},
                     {"next_number"_L1, qint64(m_nextNumber)}};
    put(base, "asked"_L1, m_asked);
    put(base, "state_event_id"_L1, m_stateEventId);
    if (!m_stretches.empty())
        put(base, "stretch_from"_L1, m_stretches.back().from);
    return base;
}

SessionTimeline SessionTimeline::fromBase(const QJsonObject &base)
{
    SessionTimeline timeline;
    timeline.m_session = Session::fromJson(base.value("session"_L1).toObject());
    timeline.m_asked = base.value("asked"_L1).toBool();
    timeline.m_stateEventId = base.value("state_event_id"_L1).toString();
    timeline.m_last.id = base.value("last_id"_L1).toString();
    timeline.m_last.type =
        eventTypeFromText(base.value("last_type"_L1).toString()).value_or(EventType::ToolEnd);
    timeline.m_last.time = timeAt(base, "last_time"_L1);
    timeline.m_nextNumber = static_cast<quint32>(base.value("next_number"_L1).toInteger());
    const QJsonArray subagents = base.value("subagents"_L1).toArray();
    for (const auto &value : subagents) {
        const QJsonObject json = value.toObject();
        timeline.m_subagents.insert(json.value("id"_L1).toString(),
                                    {json.value("type"_L1).toString(),
                                     timeAt(json, "started_at"_L1), timeAt(json, "last_at"_L1)});
    }
    if (const Time from = timeAt(base, "stretch_from"_L1); isSet(from))
        timeline.mark(from);
    return timeline;
}

bool SessionTimeline::isNext(const Event &event) const
{
    return !isSet(m_last.time) || (happenedBefore(m_last, event) && event.time >= m_derivedUntil);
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
        act(event, rules);
        return;
    }
    if (!isSet(m_session.startedAt) && event.type != EventType::CiWaitEnd)
        describe(event); // the session is not known yet from an event of its own
    if (event.type == EventType::Summary) {
        m_session.summary = event.summary;
        m_session.summaryAt = event.time;
        m_session.summarySource = event.summarySource;
        Entry &entry = add(event.time, ActivityKind::Summary);
        entry.summary = event.summary;
        entry.summarySource = event.summarySource;
    } else if (event.type == EventType::PullRequestLink) {
        link(event);
    } else if (!m_session.waitPr.isEmpty() &&
               (event.waitPr.isEmpty() || event.waitPr == m_session.waitPr)) {
        endCiWait(event.time, plainWord(event.reason));
    }
}

// An event of the session's own.
void SessionTimeline::act(const Event &event, const Rules &rules)
{
    const bool isFirst = !isSet(m_session.startedAt);
    const bool wasStuck = m_session.stuck;
    const SessionState previous = m_session.state;

    describe(event);
    if (!event.agentVersion.isEmpty())
        m_session.agentVersion = event.agentVersion;
    for (auto it = event.agentData.begin(); it != event.agentData.end(); ++it)
        m_session.agentData.insert(it.key(), it.value());
    if (event.titleSource == TitleSource::Custom ||
        (event.titleSource == TitleSource::Prompt && m_session.title.isEmpty())) {
        m_session.title = event.title;
        m_session.titleSource = event.titleSource;
    }
    if (event.repos)
        m_session.repos = *event.repos;
    if (event.tokens)
        m_session.tokens = event.tokens;
    if (event.open)
        m_session.open = *event.open;
    link(event);
    if (isFirst)
        m_session.startedAt = event.time;
    m_session.lastEventAt = event.time;
    if (event.type == EventType::TurnStart)
        m_session.lastPromptAt = event.time;
    m_session.stuck = false;

    follow(event, rules);
    const QString wait = ciWaitAfter(event, m_session.waitPr);
    if (wait != m_session.waitPr)
        m_session.waitSince = wait.isEmpty() ? kNoTime : event.time;
    m_session.waitPr = wait;

    Situation before;
    if (!isFirst)
        before.state = previous;
    before.needs = m_session.needs;
    before.asked = m_asked;
    before.subagents = m_session.subagents;
    before.waitsOnCi = !wait.isEmpty();
    if (const auto state = stateAfter(event, before)) {
        if (isFirst || *state != previous) {
            m_session.stateSince = event.time;
            m_stateEventId = event.id;
        }
        m_session.state = *state;
        m_session.stateEvent = event.nativeEvent;
        m_session.needs = *state == SessionState::NeedsInput ? event.needs : std::nullopt;
        m_asked = *state == SessionState::NeedsInput && isQuestion(event);
    } else if (isFirst) {
        m_session.stateSince = event.time;
    }
    mark(event.time);
    m_stretches.back().lastEvent = event.time;

    if (event.type == EventType::SessionStart && event.source != QLatin1String(kSourceCompact)) {
        add(event.time, ActivityKind::Start).detail = plainWord(event.source);
    } else if (event.type == EventType::SessionEnd) {
        if (isFirst || previous != SessionState::Ended)
            add(event.time, ActivityKind::End).detail = plainWord(event.reason);
    } else if (isFirst || wasStuck || m_session.state != previous) {
        // A stuck spell has a visible end, also when the state is the same again.
        addStateEntry(event.time, previous);
    }
}

void SessionTimeline::describe(const Event &event)
{
    m_session.machine = event.machine;
    if (!event.account.isEmpty())
        m_session.account = event.account;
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
}

void SessionTimeline::follow(const Event &event, const Rules &rules)
{
    // Its end was lost: a crash, or an interrupt. Otherwise it would keep its session in the
    // background at the end of every later turn.
    if (rules.subagentQuiet > 0ms) {
        m_subagents.removeIf(
            [&](const auto &it) { return event.time - it.value().lastAt > rules.subagentQuiet; });
    }
    const bool isNewProcess = event.type == EventType::SessionStart &&
                              (event.source == "startup"_L1 || event.source == "resume"_L1);
    if (event.type == EventType::SessionEnd || isNewProcess) {
        m_subagents.clear();
    } else if (!event.subagentId.isEmpty()) {
        const auto it = m_subagents.find(event.subagentId);
        if (event.type == EventType::SubagentEnd)
            m_subagents.remove(event.subagentId);
        else if (it != m_subagents.end())
            it->lastAt = event.time;
        else if (event.type == EventType::SubagentStart)
            m_subagents.insert(event.subagentId, {event.subagentType, event.time, event.time});
    }
    m_session.subagents = static_cast<int>(m_subagents.size());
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

        const bool getsStuck = isSet(stuckAt) && stuckAt <= now;
        const bool waitEnds = isSet(waitEndsAt) && waitEndsAt <= now;
        if (!getsStuck && !waitEnds)
            return changed;
        changed = true;
        if (waitEnds && (!getsStuck || waitEndsAt <= stuckAt)) {
            m_derivedUntil = std::max(m_derivedUntil, waitEndsAt);
            endCiWait(waitEndsAt, u"cap"_s);
        } else {
            m_derivedUntil = std::max(m_derivedUntil, stuckAt);
            m_session.stuck = true;
            add(stuckAt, ActivityKind::Stuck);
            mark(stuckAt);
        }
    }
}

void SessionTimeline::endCiWait(Time time, const QString &reason)
{
    m_session.waitPr.clear();
    m_session.waitSince = kNoTime;
    if (m_session.state != SessionState::Background || m_session.subagents > 0)
        return;
    m_session.state = SessionState::Ready;
    m_session.stateSince = time;
    m_session.stateEvent.clear();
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
    if (m_session.state == SessionState::Background && m_session.subagents > 0)
        return rules.backgroundStuck;
    return 0ms;
}

SessionTimeline::Entry &SessionTimeline::add(Time time, ActivityKind kind)
{
    Entry entry{};
    entry.number = m_nextNumber++;
    entry.time = time;
    entry.kind = kind;
    entry.state = m_session.state;
    return m_entries.emplace_back(std::move(entry));
}

void SessionTimeline::addStateEntry(Time time, SessionState from)
{
    Entry &entry = add(time, ActivityKind::State);
    entry.from = from;
    if (m_session.state == SessionState::Background) {
        entry.subagents = m_session.subagents;
        entry.waitPr = m_session.waitPr;
    }
}

SessionTimeline::Spent SessionTimeline::spent() const
{
    switch (m_session.state) {
    case SessionState::Ended:
        return Spent::Nowhere;
    case SessionState::NeedsInput:
    case SessionState::Ready:
    case SessionState::Error:
        return Spent::Waiting;
    case SessionState::Working:
        return m_session.stuck ? Spent::Idle : Spent::Working;
    case SessionState::Background:
        return m_session.stuck || m_session.subagents == 0 ? Spent::Idle : Spent::Working;
    case SessionState::Idle:
    case SessionState::Unknown:
        break;
    }
    return Spent::Idle;
}

// Begins a new stretch when something that it holds has changed.
void SessionTimeline::mark(Time time)
{
    const Stretch next{time, m_session.lastEventAt, m_session.state, m_session.stuck, spent()};
    if (!m_stretches.empty()) {
        Stretch &last = m_stretches.back();
        if (last.state == next.state && last.stuck == next.stuck && last.spent == next.spent)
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
}

WorkTimes SessionTimeline::timesIn(Time from, Time to) const
{
    std::chrono::milliseconds working{0};
    std::chrono::milliseconds waiting{0};
    std::chrono::milliseconds idle{0};
    for (auto it = m_stretches.begin(); it != m_stretches.end() && it->from < to; ++it) {
        const auto next = it + 1;
        const Time begin = std::max(it->from, from);
        const Time end = next == m_stretches.end() ? to : std::min(next->from, to);
        if (end <= begin)
            continue;
        if (it->spent == Spent::Working)
            working += end - begin;
        else if (it->spent == Spent::Waiting)
            waiting += end - begin;
        else if (it->spent == Spent::Idle)
            idle += end - begin;
    }
    return {toSeconds(working), toSeconds(waiting), toSeconds(idle)};
}

std::optional<SessionTimeline::Moment> SessionTimeline::momentBefore(Time time) const
{
    const auto after = std::find_if(m_stretches.rbegin(), m_stretches.rend(),
                                    [time](const Stretch &stretch) { return stretch.from < time; });
    if (after == m_stretches.rend())
        return std::nullopt;
    return Moment{after->state, after->stuck, after->lastEvent, after == m_stretches.rbegin()};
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
