#include "collector/Board.h"

#include "collector/ClockAhead.h"
#include "collector/StateRules.h"
#include "collector/StepTimes.h"
#include "protocol/Text.h"
#include "secure/ShownName.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QUuid>

#include <algorithm>
#include <iterator>
#include <tuple>
#include <utility>
#include <vector>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr qsizetype kMaxCategoryName = 64;
constexpr qsizetype kMaxAccountName = 64;
// How many sessions one step of the pruning goes through, so that it never holds the event loop for
// long.
constexpr int kPruneSessions = 20;
// The same for the sessions that it deletes, which takes far less for each.
constexpr qsizetype kDeleteSessions = 100;
constexpr auto kNoticesFor = 1h;
// A device keeps no more notifications than this (NoticeState), and most far fewer.
constexpr int kHandledTold = 200;
// The level and the switches of one session. A newer collector may send marks of switches that this
// one does not have, and they are kept for it, but no more than this.
constexpr qsizetype kMaxAttentionRows = 32;
// A status is news only when the session, or what a forge said of it, is no older than this.
constexpr auto kFreshStatus = 30min;
// A session that said nothing for longer than this did nothing on the days after it either.
constexpr std::chrono::days kQuietDays{31};
// How many days a session's history gives at most, the newest ones.
constexpr qsizetype kMaxHistoryDays = 1000;

// For new categories, in this order.
constexpr QLatin1StringView kColors[] = {
    "#0d6efd"_L1, "#198754"_L1, "#d63384"_L1, "#fd7e14"_L1,
    "#6f42c1"_L1, "#20c997"_L1, "#dc3545"_L1, "#6c757d"_L1,
};

// The kinds of the notices about a wait: what the session needs me for, not how its work stands.
const QStringList &waitNoticeKinds()
{
    static const QStringList kinds{u"needs_input"_s, u"may_need_input"_s, u"error"_s, u"stuck"_s};
    return kinds;
}

// Of a session whose level tells of it. It has no setting.
const QString kTurnFinished = u"turn_finished"_s;

Wait waitFor(const SessionTimeline::Finish &finish)
{
    return {kTurnFinished, kTurnFinished + u':' + finish.eventId, finish.at};
}

QString unusedColor(const QList<Category> &categories)
{
    for (const QLatin1StringView color : kColors) {
        if (std::none_of(categories.begin(), categories.end(),
                         [color](const Category &c) { return c.color == color; }))
            return color;
    }
    return kColors[static_cast<std::size_t>(categories.size()) % std::size(kColors)];
}

QString cleanColor(const QString &color)
{
    static const QRegularExpression pattern(u"^#[0-9a-f]{6}\\z"_s);
    const QString clean = color.trimmed().toLower();
    if (!pattern.match(clean).hasMatch())
        throw RequestError(RequestError::Kind::Invalid, u"the color is not #rrggbb"_s);
    return clean;
}

std::vector<Event> inOrder(std::vector<Event> events)
{
    std::sort(events.begin(), events.end(), happenedBefore);
    return events;
}

// It ended without ever being asked anything, as an agent that was opened and closed again. Worked
// out, not stored, so that a prompt that comes late brings it back. Brought back by hand after its
// last event, it shows.
bool endedEmpty(const Session &session, Time unarchivedAt)
{
    return session.state == SessionState::Ended && !isSet(session.lastPromptAt) &&
           unarchivedAt < session.lastEventAt;
}

// The name of the machine in an event of `sender`. It is the machine's own to say, as its user can
// change it after pairing and its UI knows its sessions by it, but for the name of another one.
QString machineNameIn(const Event &event, const EventSender &sender)
{
    const auto isSaid = [said = toShownName(event.machine)](const QString &name) {
        return name.compare(said, Qt::CaseInsensitive) == 0;
    };
    const bool isAnothers = sender.machine != 0 && !isSaid(sender.name) &&
                            std::any_of(sender.others.begin(), sender.others.end(), isSaid);
    return isAnothers ? sender.name : event.machine;
}

} // namespace

// Where an entry is in the feed. Two entries of the same time are ordered by session and number, so
// that a page never skips or repeats one.
struct Board::Place {
    const SessionTimeline::Entry *entry;
    const Member *member;

    auto key() const
    {
        return std::tuple(entry->time, member->timeline.session().id, entry->number);
    }
    QString cursor() const
    {
        return u"%1.%2.%3"_s.arg(entry->time.time_since_epoch().count())
            .arg(entry->number)
            .arg(member->timeline.session().id);
    }
};

Board::Settings Board::defaultSettings()
{
    return {Rules(),
            [] {
                return std::chrono::floor<std::chrono::milliseconds>(
                    std::chrono::system_clock::now());
            },
            QTimeZone::systemTimeZone()};
}

Board::Board(Store &store, Settings settings, QObject *parent)
    : QObject(parent), m_store(store), m_settings(std::move(settings))
{
    load();
}

void Board::setRules(const Rules &rules, const NoticeRules &notices)
{
    if (rules == m_settings.rules && notices == m_settings.notices)
        return;
    const Settings settings = m_settings;
    Members members = std::exchange(m_members, {});
    m_settings.rules = rules;
    m_settings.notices = notices;
    try {
        load();
    } catch (...) {
        m_settings = settings;
        m_members = std::move(members);
        throw;
    }
    QSet<QString> ids;
    for (const auto &[id, member] : m_members)
        ids.insert(id);
    if (!ids.isEmpty())
        emit sessionsChanged(ids);
    emit activityChanged();
}

void Board::load()
{
    m_categories = m_store.categories();
    m_accountNames = m_store.accountNames();
    m_looks = m_store.looks();
    m_logStart = m_store.logStart();
    QStringList fromBefore; // sessions, for which nobody noted what I have seen
    const QList<Store::StoredSession> stored = m_store.sessions();
    for (const Store::StoredSession &session : stored) {
        Member &member = m_members[session.id];
        member.archived = session.archived;
        member.unarchivedAt = session.unarchivedAt;
        member.isCategoryManual = session.isCategoryManual;
        member.categoryId = session.categoryId;
        member.marks = session.marks;
        member.isOtherComputers = session.isOtherComputers;
        member.owner = session.owner;
        member.asideWait = session.asideWait;
        member.seen = session.seen.value_or(Store::Seen());
        if (!session.seen)
            fromBefore.append(session.id);
        member.attention = session.attention;
        member.title = session.title;
        member.told = session.told;
        if (!session.base.isEmpty())
            member.timeline = SessionTimeline::fromBase(session.base);
    }
    // The log comes session by session, and the events of one time in no certain order.
    std::vector<Event> events;
    const auto finish = [&] {
        if (events.empty())
            return;
        Member &member = m_members[events.front().sessionKey()];
        for (const Event &event : inOrder(std::exchange(events, {})))
            member.timeline.apply(event, m_settings.rules);
    };
    m_store.readEvents({}, [&](Event &&event) {
        if (!events.empty() && events.front().sessionKey() != event.sessionKey())
            finish();
        events.push_back(std::move(event));
    });
    finish();

    const Time time = now();
    for (auto &[id, member] : m_members) {
        member.timeline.trim(m_logStart);
        member.timeline.advance(time, m_settings.rules);
    }
    for (auto &[id, member] : m_members)
        estimateTasks(member);
    if (!fromBefore.isEmpty()) {
        Store::Transaction transaction(m_store);
        for (const QString &id : std::as_const(fromBefore)) {
            Member &member = m_members.at(id);
            member.seen = {.until = member.timeline.cameUntil(), .at = time};
            m_store.setSeen(id, member.seen);
        }
        transaction.commit();
    }
    for (auto &[id, member] : m_members)
        noteClock(member, time);
    const QList<Notice> notices = m_store.noticesAfter(0, m_logStart);
    for (const Notice &notice : notices) {
        if (const auto member = m_members.find(notice.sessionId); member != m_members.end())
            addToFeed(member->second, notice);
    }
    watchKinds(time);
    m_currentHour = hourStart(time);
    m_settledAt = time;
}

// A kind that was not on before starts with what begins from now on: what waits already was seen,
// and a changed setting must not bring it all up at once.
void Board::watchKinds(Time now)
{
    const QStringList before = m_store.watchedKinds();
    QStringList watched;
    for (const QString &kind : waitNoticeKinds()) {
        if (m_settings.notices.isOn(kind))
            watched.append(kind);
    }
    m_newKinds.clear();
    for (const QString &kind : statusNoticeKinds()) {
        if (!m_settings.notices.isOn(kind))
            continue;
        watched.append(kind);
        if (!before.contains(kind))
            m_newKinds.append(kind); // told of at the first tick, when the forges are there
    }
    if (watched == before)
        return;
    Store::Transaction transaction(m_store);
    for (auto &[id, member] : m_members) {
        QList<Wait> waits = untoldWaits(member, now);
        // Without a setting, a kind was never off.
        waits.removeIf([&before](const Wait &wait) {
            return before.contains(wait.kind) || wait.kind == kTurnFinished;
        });
        storeTold(id, waits);
        countAsTold(member, waits); // a failure here ends the start
    }
    m_store.setWatchedKinds(watched);
    transaction.commit();
}

// The session from what is stored, as it is after a late event.
SessionTimeline Board::rebuilt(const QString &id) const
{
    SessionTimeline timeline;
    const QJsonObject base = m_store.base(id);
    if (!base.isEmpty())
        timeline = SessionTimeline::fromBase(base);
    std::vector<Event> events;
    m_store.readEvents(id, [&events](Event &&event) { events.push_back(std::move(event)); });
    for (const Event &event : inOrder(std::move(events)))
        timeline.apply(event, m_settings.rules);
    timeline.trim(m_logStart);
    return timeline;
}

QMap<qsizetype, QString> Board::apply(const QList<Event> &events, const EventSender &sender)
{
    QMap<qsizetype, QString> refused;
    std::map<QString, std::vector<Event>> added;
    QSet<QString> unarchived;
    QSet<QString> ofOthers; // that were not so before
    QSet<QString> taken;    // that belong to the sender from now on
    // Until when I have seen a session, by the events that say so.
    std::map<QString, Time> seenUntil;
    std::map<QString, Store::Seen> seen; // those of them that say something new
    {
        Store::Transaction transaction(m_store);
        QSet<QString> known;
        const Time time = now();
        for (qsizetype i = 0; i < events.size(); ++i) {
            Event event = dated(events.at(i), time);
            event.machine = machineNameIn(event, sender);
            // The log has forgotten that time, and with it whether it ever had this event.
            if (event.time < m_logStart)
                continue;
            const QString id = event.sessionKey();
            const auto member = m_members.find(id);
            const qint64 owner = member == m_members.end() ? 0 : member->second.owner;
            if (const auto other = sender.others.find(owner); other != sender.others.end()) {
                refused.insert(i, u"the session is of \"%1\", which is paired with this collector "
                                  "too"_s.arg(*other));
                continue;
            }
            // It says something of me and nothing of the session, so the log does not get it. One
            // for a session that is not known makes none.
            if (event.type == EventType::Seen) {
                if (member != m_members.end() || known.contains(id))
                    seenUntil[id] = std::max(seenUntil[id], event.seenUntil);
                continue;
            }
            if (member == m_members.end() && !known.contains(id)) {
                // It is another session's: this one would stay without any event.
                if (m_store.hasEvent(event.id))
                    continue;
                // Known only from a summary: kept out of sight until it does something itself.
                m_store.addSession(id, true);
                known.insert(id);
            }
            // Whether the event is new or not: an event of the session's own computer comes only
            // from there.
            if (sender.isOtherComputer && !ofOthers.contains(id) &&
                (member == m_members.end() || !member->second.isOtherComputers)) {
                m_store.setOtherComputers(id);
                ofOthers.insert(id);
            }
            if (!m_store.addEvent(event))
                continue;
            added[id].push_back(event);
            if (sender.machine != 0 && owner != sender.machine && !taken.contains(id)) {
                m_store.setOwner(id, sender.machine);
                taken.insert(id);
            }
            // Something new from the session itself brings it back from the archive.
            if (!isAside(event) && (member == m_members.end() ||
                                    (event.time > member->second.timeline.session().lastEventAt &&
                                     !member->second.timeline.isRepeat(event))))
                unarchived.insert(id);
        }
        for (const QString &id : std::as_const(unarchived)) {
            const auto member = m_members.find(id);
            m_store.setArchived(id, false,
                                member == m_members.end() ? kNoTime : member->second.unarchivedAt);
        }
        // No mark: the session's computer sends the event to a primary and its secondary alike.
        for (const auto &[id, until] : seenUntil) {
            const auto member = m_members.find(id);
            const Store::Seen before =
                member == m_members.end() ? Store::Seen() : member->second.seen;
            const Store::Seen look = storeSeen(id, before, until, time, false);
            if (look != before)
                seen.emplace(id, look);
        }
        transaction.commit();
    }
    for (const QString &id : std::as_const(ofOthers)) {
        if (const auto member = m_members.find(id); member != m_members.end())
            member->second.isOtherComputers = true;
    }
    if (added.empty() && seen.empty())
        return refused;

    const Time time = now();
    QSet<QString> changed;
    for (auto &[id, sessionEvents] : added) {
        const bool isNew = !m_members.contains(id);
        Member &member = m_members[id];
        if (isNew)
            member.archived = true;
        if (ofOthers.contains(id))
            member.isOtherComputers = true;
        if (taken.contains(id))
            member.owner = sender.machine;
        if (unarchived.contains(id))
            member.archived = false;
        sessionEvents = inOrder(std::move(sessionEvents));
        if (member.timeline.isNext(sessionEvents.front())) {
            for (const Event &event : sessionEvents)
                member.timeline.apply(event, m_settings.rules);
        } else {
            member.timeline = rebuilt(id);
        }
        member.timeline.advance(time, m_settings.rules);
        estimateTasks(member);
        noteClock(member, time);
        changed.insert(id);
    }
    for (const auto &[id, look] : seen) {
        Member &member = m_members.at(id);
        member.seen = look;
        if (noteClock(member, time))
            changed.insert(id);
    }
    if (!changed.isEmpty())
        emit sessionsChanged(changed);
    if (!added.empty())
        emit activityChanged();
    return refused;
}

// The event as it is logged. One from a clock that is far ahead counts with the time it arrived, or
// it would stay the newest for as long as the clock was wrong. It is logged so, and an event is
// logged once, so the time stays when the same event is sent again.
Event Board::dated(Event event, Time now)
{
    const Time latest = now + kClockAhead;
    if (event.time > latest) {
        // They come in the order in which they happened, which one time for all would lose.
        const bool isRightAfter = m_lastArrival >= now && m_lastArrival - now < 1min;
        m_lastArrival = isRightAfter ? m_lastArrival + 1ms : now;
        event.time = m_lastArrival;
        // The log has other times for the events of that clock, so this one says nothing there.
        event.seenUntil = kNoTime;
    }
    if (event.lastSeenAt > latest)
        event.lastSeenAt = event.time;
    if (event.repos) {
        for (Repo &repo : *event.repos) {
            if (repo.touchedAt > latest)
                repo.touchedAt = event.time;
            if (repo.changedAt > latest)
                repo.changedAt = event.time;
        }
    }
    return event;
}

void Board::endCiWait(const QString &sessionId, const QString &waitPr, const QString &reason)
{
    const Session &session = member(sessionId).timeline.session();
    if (session.waitPr.isEmpty() || (!waitPr.isEmpty() && waitPr != session.waitPr))
        return;
    Event event;
    event.id = u"ci-wait-end:"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
    event.type = EventType::CiWaitEnd;
    event.agent = session.agent;
    event.sessionId = session.id.sliced(session.agent.size() + 1);
    event.machine = session.machine;
    event.time = now();
    event.reason = reason;
    event.waitPr = session.waitPr;
    apply({event});
}

Board::Member &Board::member(const QString &id)
{
    const auto it = m_members.find(id);
    if (it == m_members.end())
        throw RequestError(RequestError::Kind::NotFound, u"no session \"%1\""_s.arg(id));
    return it->second;
}

bool Board::isStale(const Member &member, Time now) const
{
    const Session &session = member.timeline.session();
    // One that I keep on the board can rest for as long as it likes. At work and silent for so
    // long, it has probably crashed.
    const bool rests =
        session.state == SessionState::Finished || session.state == SessionState::Idle ||
        session.state == SessionState::NeedsInput || session.state == SessionState::Error;
    if (rests && isKept(member))
        return false;
    const auto limit = m_settings.rules.stale;
    return limit > 0ms && isSet(session.lastEventAt) && session.state != SessionState::Ended &&
           now - session.lastEventAt >= limit;
}

Time Board::unseenSince(const Member &member, Time now) const
{
    if (isArchived(member) || levelOf(member).hidesNews)
        return kNoTime;
    return member.timeline.newsSince(member.seen.until, now,
                                     m_settings.notices.afterFor(kTurnFinished),
                                     m_settings.rules.newBadge);
}

Time Board::shownUntil(const Member &member, Time now) const
{
    const Session session = labeled(member);
    Time until = std::max(member.timeline.cameUntil(), session.summaryAt);
    for (const RepoStatus &repo : session.forge) {
        for (const PullStatus &pull : repo.pulls) {
            const Time merged = isSet(pull.mergedAt) ? pull.mergedAt : pull.mergeSeenAt;
            if (merged <= now)
                until = std::max(until, merged);
        }
    }
    return until;
}

Time Board::seenUntil(const Member &member)
{
    return std::max(member.seen.until, member.timeline.session().myPromptAt);
}

bool Board::noteClock(Member &member, Time now) const
{
    const bool wasStale = std::exchange(member.stale, isStale(member, now));
    const Time unseenBefore = std::exchange(member.unseenSince, unseenSince(member, now));
    const Time seenBefore = std::exchange(member.seenUntil, seenUntil(member));
    return member.stale != wasStale || member.unseenSince != unseenBefore ||
           member.seenUntil != seenBefore;
}

Store::Seen Board::storeSeen(const QString &id, const Store::Seen &before, Time until, Time at,
                             bool isMine)
{
    if (until <= before.until)
        return before;
    Store::Seen seen = before;
    seen.until = until;
    seen.at = at;
    if (isMine) {
        seen.changed = m_store.nextMarkNumber();
        seen.isUnsent = true;
    }
    m_store.setSeen(id, seen);
    return seen;
}

std::map<QString, Store::Seen> Board::seenToSendAnew() const
{
    std::map<QString, Store::Seen> all;
    for (const auto &[id, member] : m_members) {
        // An archived one shows no news, and most sessions are archived.
        if (member.archived || !isSet(member.seen.until) || member.seen.isUnsent)
            continue;
        Store::Seen seen = member.seen;
        seen.isUnsent = true;
        all.emplace(id, seen);
    }
    return all;
}

SessionCategory Board::categoryOf(const Member &member) const
{
    using Source = SessionCategory::Source;
    SessionCategory category;
    if (member.isCategoryManual) {
        category.source = Source::Manual;
        category.id = member.categoryId;
    } else if (const auto it = m_categories.projects.find(member.timeline.session().project);
               it != m_categories.projects.end()) {
        category.source = Source::Project;
        category.id = it.value();
    }
    for (const Category &known : m_categories.categories) {
        if (known.id == category.id) {
            category.name = known.name;
            category.color = known.color;
        }
    }
    return category;
}

// My name for it.
QString Board::accountOf(const Member &member) const
{
    return m_accountNames.value(member.timeline.session().accountId);
}

QString Board::titleOf(const Member &member)
{
    return member.title.text.isEmpty() ? member.timeline.session().title : member.title.text;
}

Session Board::labeled(const Member &member) const
{
    Session session = member.timeline.session();
    if (!member.title.text.isEmpty()) {
        session.isRenamed = true;
        session.originalTitle = std::exchange(session.title, member.title.text);
    }
    session.category = categoryOf(member);
    session.account = accountOf(member);
    if (const AttentionLevel &level = levelOf(member); !level.choice.isDefault) {
        const Store::Attention &said = *member.attention.constFind(Store::Attention::kLevel);
        session.attention = SessionAttention{.level = level.choice.id,
                                             .note = said.note,
                                             .since = said.since,
                                             .counts = counts(member, now()),
                                             .dimmed = level.isDimmed,
                                             .held = level.isHeld};
    }
    for (const AttentionSwitch &one : m_settings.attention.switches) {
        if (member.attention.value(one.choice.id).value == Store::Attention::kOn)
            session.switches.append(one.choice.id);
    }
    return session;
}

bool Board::isArchived(const Member &member) const
{
    return member.archived ||
           (endedEmpty(member.timeline.session(), member.unarchivedAt) && !isKept(member));
}

const AttentionLevel &Board::levelOf(const Member &member) const
{
    const AttentionTable &table = m_settings.attention;
    const auto said = member.attention.constFind(Store::Attention::kLevel);
    const AttentionLevel *level =
        said == member.attention.constEnd() ? nullptr : table.level(said->value);
    // One of a newer version is kept, and does nothing here.
    if (!level)
        return table.defaultLevel();
    const bool hasEnded = [&] {
        switch (level->ends) {
        case AttentionLevel::Ends::Prompt:
            // Worked out and not stored, so that a prompt that comes late ends it too.
            return member.timeline.session().myPromptAt > said->since;
        case AttentionLevel::Ends::Finished: {
            // By what was told, which is stored: no late event changes that.
            if (member.told.value(kTurnFinished, kNoTime) > said->knownUntil)
                return true;
            // Nobody has to tell of a turn after which I prompted the session myself. It can have
            // been told elsewhere, before its events came here.
            const std::optional<Wait> past = pastFinish(member);
            return past && member.timeline.session().myPromptAt > past->since;
        }
        case AttentionLevel::Ends::Never:
            break;
        }
        return false;
    }();
    return hasEnded ? table.defaultLevel() : *level;
}

std::optional<Wait> Board::pastFinish(const Member &member) const
{
    const Time known = member.attention.value(Store::Attention::kLevel).knownUntil;
    const auto finish =
        member.timeline.pastFinish(known, m_settings.notices.afterFor(kTurnFinished));
    return finish ? std::optional(waitFor(*finish)) : std::nullopt;
}

bool Board::isKept(const Member &member) const
{
    return levelOf(member).isKept || hasSwitch(member, &AttentionSwitch::isKept);
}

bool Board::hasSwitch(const Member &member, bool AttentionSwitch::*effect) const
{
    return std::ranges::any_of(m_settings.attention.switches, [&](const AttentionSwitch &one) {
        return one.*effect && member.attention.value(one.choice.id).value == Store::Attention::kOn;
    });
}

bool Board::isKept(const QString &id) const
{
    const auto found = m_members.find(id);
    return found != m_members.end() && isKept(found->second);
}

Board::NoticeWay Board::noticeWay(const Member &member, const QString &kind) const
{
    switch (levelOf(member).notifyOf(kind)) {
    case AttentionLevel::Notify::Silent:
        return NoticeWay::Silent;
    case AttentionLevel::Notify::Always:
        return NoticeWay::Tell;
    case AttentionLevel::Notify::AsSet:
        break;
    }
    return m_settings.notices.isOn(kind) ? NoticeWay::Tell : NoticeWay::Off;
}

Board::NoticeWay Board::noticeWay(const QString &id, const QString &kind) const
{
    const auto found = m_members.find(id);
    return found == m_members.end() ? NoticeWay::Off : noticeWay(found->second, kind);
}

bool Board::isLeftOut(const Member &member, const QString &wait) const
{
    if (wait.isEmpty() || !levelOf(member).leavesOutOpen())
        return false;
    const Store::Attention said = member.attention.value(Store::Attention::kLevel);
    if (said.wait.isEmpty() || said.wait == wait)
        return !said.wait.isEmpty();
    // The level can come from another collector, which has an event that this one does not have, or
    // the other way round. Then the same question can go by another event. All times here are of
    // the session's computer. What it asked after the level was set is always a new question.
    const Session &session = member.timeline.session();
    const bool asks = session.state == SessionState::NeedsInput ||
                      session.state == SessionState::Error || session.asksMeanwhile();
    const Time asked = asks ? member.timeline.askedAt() : session.lastEventAt;
    if (asked > said.knownUntil)
        return false;
    // One that came late, from between the question that I saw and the moment when I set the level,
    // is new too.
    const std::optional<Time> seen = m_store.eventTime(said.wait);
    return !seen || asked < *seen;
}

bool Board::counts(const Member &member, Time now) const
{
    const QString wait = waitOf(member, now);
    if (wait.isEmpty() || wait == member.asideWait || isLeftOut(member, wait))
        return false;
    const SessionState state = member.timeline.session().state;
    switch (levelOf(member).counts) {
    case AttentionLevel::Counts::All:
        return true;
    case AttentionLevel::Counts::New:
        return state == SessionState::NeedsInput || state == SessionState::Error;
    case AttentionLevel::Counts::None:
        break;
    }
    return false;
}

Session Board::described(const Member &member, Time now) const
{
    Session session = labeled(member);
    session.archived = isArchived(member);
    session.stale = isStale(member, now);
    // Old news is not a crash to look at now.
    session.stuck = session.stuck && !session.stale;
    session.unseenSince = unseenSince(member, now);
    session.seenUntil = seenUntil(member);
    session.times = member.timeline.timesIn(kNoTime, now);
    session.tasksRest = member.timeline.tasksRest();
    session.tasksEstimates = member.estimate.estimates;
    addStatus(session, member);
    return session;
}

void Board::estimateTasks(Member &member) const
{
    const Session &session = member.timeline.session();
    const int left = stepsLeft(session.tasks);
    if (left == 0 || !isSet(session.tasksSince) || session.state == SessionState::Ended) {
        member.estimate = {};
        return;
    }
    const Time since = session.stepsDoneAt();
    StepEstimate &known = member.estimate;
    if (known.listSince == session.tasksSince && known.stepSince == since && known.left == left)
        return;
    const auto before =
        std::chrono::duration_cast<std::chrono::seconds>(since - session.tasksSince);
    StepTimes times(left, before.count() - member.timeline.tasksRest().done);
    for (const auto &[id, other] : m_members)
        times.add(other.timeline.pastSteps());
    known = {session.tasksSince, since, left, times.estimates()};
}

QString Board::waitOf(const Member &member, Time now) const
{
    Session session = member.timeline.session();
    session.stuck = session.stuck && !isStale(member, now);
    return waitForMe(session, member.timeline.askEventId());
}

void Board::addStatus(Session &session, const Member &member) const
{
    const Time time = now();
    if (m_forges)
        session.forge = m_forges->statusOf(session);
    session.status = statusOf(session);
    session.work = workOf(session, time, m_settings.rules.prAfterWork);
    session.wait = waitOf(member, time);
    const bool isAside =
        session.wait == member.asideWait ||
        (levelOf(member).open == AttentionLevel::Open::SetAside && isLeftOut(member, session.wait));
    if (!session.wait.isEmpty() && isAside)
        session.status = {SessionStatus::Kind::SetAside};
}

// What its pull requests or its branch wait for counts as left once the session has stopped for a
// while. Nothing is logged for it: it is read from the clock, as a stuck spell is.
bool Board::isGraceOver(const Session &session, Time from, Time to) const
{
    if (!isSet(from) ||
        (session.state != SessionState::Finished && session.state != SessionState::Idle))
        return false;
    const std::chrono::milliseconds grace = m_settings.rules.prAfterWork;
    const auto isOver = [&](std::chrono::milliseconds time) {
        const Time end = session.stateSince + time;
        return time > 0ms && from < end && end <= to;
    };
    if (!isOver(grace) && !isOver(kNotLandedAfter))
        return false;
    // Only one that left a trouble waits for its end.
    Session withForge = session;
    if (m_forges)
        withForge.forge = m_forges->statusOf(withForge);
    return workOf(withForge, from, grace) != workOf(withForge, to, grace);
}

Session Board::filterable(const Member &member, const SessionFilter &filter, Time now) const
{
    Session session = labeled(member);
    if (!filter.status.isEmpty())
        addStatus(session, member);
    if (!filter.active.isEmpty())
        session.stale = isStale(member, now);
    return session;
}

// Brings every session up to `now`, and tells what that changed.
void Board::settle(Time now)
{
    QSet<QString> changed;
    bool hasNewEntries = false;
    const Time before = std::exchange(m_settledAt, now);
    for (auto &[id, member] : m_members) {
        const bool moved = member.timeline.advance(now, m_settings.rules);
        const bool isOther = noteClock(member, now);
        if (moved || isOther || isGraceOver(member.timeline.session(), before, now))
            changed.insert(id);
        hasNewEntries = hasNewEntries || moved;
    }
    if (!changed.isEmpty())
        emit sessionsChanged(changed);
    // A new hour changes what the hours show, without any event.
    if (const Time hour = hourStart(now); hour != m_currentHour) {
        m_currentHour = hour;
        hasNewEntries = true;
    }
    if (hasNewEntries)
        emit activityChanged();
}

QList<Session> Board::sessions(bool withArchived)
{
    const Time time = now();
    settle(time);
    QList<Session> all;
    for (const auto &[id, member] : m_members) {
        if (withArchived || !isArchived(member))
            all.append(described(member, time));
    }
    std::stable_sort(all.begin(), all.end(), [](const Session &a, const Session &b) {
        return a.lastEventAt > b.lastEventAt;
    });
    return all;
}

Board::WaitingSessions Board::waitingSessions()
{
    const Time time = now();
    settle(time);
    WaitingSessions waiting;
    for (const auto &[id, member] : m_members) {
        const Session &session = member.timeline.session();
        const bool needsInput = session.state == SessionState::NeedsInput;
        const bool isOpen = needsInput || session.asksMeanwhile() || session.stillAsks;
        if (!isOpen || isArchived(member))
            continue;
        // One that goes on without the answer does not count anyway, but its notice may be open.
        const bool isOut = needsInput ? !counts(member, time)
                                      : levelOf(member).counts == AttentionLevel::Counts::None ||
                                            isLeftOut(member, member.timeline.askEventId());
        if (isOut)
            continue;
        (needsInput ? waiting.needInput : waiting.meanwhile).append(id);
    }
    return waiting;
}

Session Board::session(const QString &id)
{
    const Time time = now();
    settle(time);
    return described(member(id), time);
}

void Board::setArchived(const QString &id, bool archived)
{
    Member &found = member(id);
    // Bringing it back by hand starts its clock again, or the next tick would archive it.
    const Time time = now();
    const Time unarchivedAt = archived ? found.unarchivedAt : time;
    // Who brings it back by hand has seen what it waits for.
    const bool isBack = !archived && found.archived;
    const QList<Wait> seen = isBack ? untoldWaits(found, time) : QList<Wait>();
    const Time seenUntil = isBack ? found.timeline.cameUntil() : kNoTime;
    Store::Marks marks = found.marks;
    marks.archived = archived;
    marks.archivedAt = time;
    marks.unsent |= Store::Marks::Archive;
    Store::Transaction transaction(m_store);
    marks.changed = m_store.nextMarkNumber();
    m_store.setArchived(id, archived, unarchivedAt);
    m_store.setMarks(id, marks);
    storeTold(id, seen);
    const Store::Seen look = storeSeen(id, found.seen, seenUntil, time, true);
    transaction.commit();
    countAsTold(found, seen);
    found.seen = look;
    found.archived = archived;
    found.unarchivedAt = unarchivedAt;
    found.marks = marks;
    noteClock(found, time);
    emit sessionsChanged({id});
    emit markMade();
}

void Board::setSessionCategory(const QString &id, std::optional<qint64> categoryId)
{
    Member &found = member(id);
    const qint64 category = categoryId.value_or(0);
    if (category != 0)
        requireCategory(category);
    Store::Marks marks = found.marks;
    marks.categoryAt = now();
    marks.unsent |= Store::Marks::Category;
    Store::Transaction transaction(m_store);
    marks.changed = m_store.nextMarkNumber();
    m_store.setSessionCategory(id, categoryId.has_value(), category);
    m_store.setMarks(id, marks);
    transaction.commit();
    found.isCategoryManual = categoryId.has_value();
    found.categoryId = category;
    found.marks = marks;
    emit sessionsChanged({id});
    emit markMade();
}

void Board::setTitle(const QString &id, const QString &title)
{
    const QString clean = cleanLine(title, kMaxTitle + 1);
    if (clean.isEmpty())
        throw RequestError(RequestError::Kind::Invalid, u"the title is empty"_s);
    if (clean != cleanLine(clean, kMaxTitle)) {
        throw RequestError(RequestError::Kind::Invalid,
                           u"the title has over %1 characters"_s.arg(kMaxTitle));
    }
    // The agent's own, typed again, is none of mine.
    changeTitle(id, clean == member(id).timeline.session().title ? QString() : clean);
}

void Board::restoreTitle(const QString &id)
{
    changeTitle(id, {});
}

void Board::changeTitle(const QString &id, const QString &text)
{
    Member &found = member(id);
    if (found.title.text == text)
        return;
    Store::Title title{text, now(), 0, true};
    Store::Transaction transaction(m_store);
    title.changed = m_store.nextMarkNumber();
    m_store.setTitle(id, title);
    transaction.commit();
    found.title = title;
    emit sessionsChanged({id});
    emit activityChanged();
    emit markMade();
}

void Board::setAside(const QString &id, const QString &wait)
{
    Member &found = member(id);
    const Time time = now();
    settle(time);
    if (!wait.isEmpty() && wait != waitOf(found, time)) {
        throw RequestError(RequestError::Kind::Conflict,
                           u"the session does not wait for that any more"_s);
    }
    // Its level can have set it aside too, which I take back in the same way.
    AttentionRows attention = found.attention;
    const bool isLevels = wait.isEmpty() && isLeftOut(found, waitOf(found, time)) &&
                          levelOf(found).open == AttentionLevel::Open::SetAside;
    if (isLevels) {
        Store::Attention &said = attention[Store::Attention::kLevel];
        said.wait.clear();
        said.setAt = time;
        said.isUnsent = true;
    }
    if (wait == found.asideWait && !isLevels)
        return;
    // Who sets it aside has seen what it waits for, also when that was not told yet.
    const QList<Wait> seen = isLevels         ? openUntold(found, time)
                             : wait.isEmpty() ? QList<Wait>()
                                              : untoldWaits(found, time);
    Store::Transaction transaction(m_store);
    m_store.setAside(id, wait);
    if (isLevels) {
        const QString &name = Store::Attention::kLevel;
        attention[name].changed = m_store.nextMarkNumber();
        m_store.setAttention(id, name, attention.value(name));
    }
    storeTold(id, seen);
    const QList<qint64> handled = wait.isEmpty() ? QList<qint64>() : m_store.handleNoticesOf(id);
    const Time seenUntil = wait.isEmpty() ? kNoTime : found.timeline.cameUntil();
    const Store::Seen look = storeSeen(id, found.seen, seenUntil, time, true);
    const bool hasSeenMore = look != found.seen;
    transaction.commit();
    countAsTold(found, seen);
    found.seen = look;
    found.asideWait = wait;
    found.attention = attention;
    noteClock(found, time);
    emit sessionsChanged({id});
    if (!handled.isEmpty())
        emit noticesHandled(handled);
    if (isLevels)
        emit markMade();
    else if (hasSeenMore)
        emit lookMade();
}

void Board::setAttention(const QString &id, const QString &level,
                         const std::optional<QString> &note)
{
    const AttentionLevel *wanted = m_settings.attention.level(level);
    if (!wanted)
        throw RequestError(RequestError::Kind::Invalid, u"there is no such level"_s);
    constexpr qsizetype kMaxNote = SessionAttention::kMaxNote;
    const QString clean = cleanName(note.value_or(QString()).simplified(), kMaxNote + 1);
    if (clean != cleanName(clean, kMaxNote)) {
        throw RequestError(RequestError::Kind::Invalid,
                           u"the note has over %1 characters"_s.arg(kMaxNote));
    }
    if (wanted->choice.isDefault && !clean.isEmpty())
        throw RequestError(RequestError::Kind::Invalid, u"this level has no note"_s);
    Member &found = member(id);
    const Time time = now();
    settle(time);
    AttentionRows next = found.attention;
    Time seenUntil{};
    if (levelOf(found).choice.id == level) {
        const auto said = next.find(Store::Attention::kLevel);
        if (said == next.end() || said->value != level || !note || said->note == clean)
            return;
        said->note = clean;
        said->setAt = time;
        said->isUnsent = true;
    } else {
        const Session &session = found.timeline.session();
        // A question that waits while the session goes on is there already too.
        const QString wait =
            session.asksMeanwhile() ? found.timeline.askEventId() : waitOf(found, time);
        // As when I set it aside myself: I have read the question.
        if (wanted->open == AttentionLevel::Open::SetAside && !wait.isEmpty())
            seenUntil = found.timeline.cameUntil();
        // A computer whose clock is ahead dates my last prompt after this moment, which must not
        // end the level at once.
        next.insert(Store::Attention::kLevel, {.value = level,
                                               .note = clean,
                                               .since = std::max(time, session.myPromptAt),
                                               .setAt = time,
                                               .wait = wait,
                                               .knownUntil = found.timeline.cameUntil(),
                                               .changed = 0,
                                               .isUnsent = true});
    }
    changeAttention(id, found, next, time, time, seenUntil);
    emit markMade();
}

void Board::setSwitches(const QString &id, const QMap<QString, bool> &switches)
{
    for (const QString &name : switches.keys()) {
        if (!m_settings.attention.switchOf(name))
            throw RequestError(RequestError::Kind::Invalid, u"there is no such switch"_s);
    }
    Member &found = member(id);
    const Time time = now();
    settle(time);
    AttentionRows next = found.attention;
    for (const auto &[name, isOn] : switches.asKeyValueRange()) {
        const QString value = isOn ? Store::Attention::kOn : Store::Attention::kOff;
        if (isOn != (next.value(name).value == Store::Attention::kOn))
            next.insert(name, {value, {}, time, time, {}, kNoTime, 0, true});
    }
    if (next == found.attention)
        return;
    changeAttention(id, found, next, time, time);
    emit markMade();
}

// What I say counts from now on. What was there before is seen, so that neither a new level nor the
// end of one brings it up later: only what is told both before and after is left to be told. A
// level that comes from another collector can be older than what the session waits for: that goes
// by the new level alone, as it did there.
void Board::changeAttention(const QString &id, Member &found, const AttentionRows &next, Time now,
                            Time at, Time seenUntil)
{
    const auto level = [](const AttentionRows &rows) {
        const Store::Attention said = rows.value(Store::Attention::kLevel);
        return std::pair(said.value, said.since);
    };
    const AttentionRows old = found.attention;
    const bool isNewLevel = level(next) != level(old);
    const Store::Attention said = next.value(Store::Attention::kLevel);
    const bool isOtherWait = isNewLevel || said.wait != old.value(Store::Attention::kLevel).wait;
    const auto isLater = [&](const Wait &wait) {
        return isNewLevel && wait.since > said.knownUntil;
    };
    Session session = found.timeline.session();
    addStatus(session, found);
    const std::optional<StatusNews> news = statusNews(session);
    const auto isNewsTold = [&] { return news && noticeWay(found, news->kind) == NoticeWay::Tell; };
    const QList<Wait> toldBefore = untoldWaits(found, now);
    const QList<Wait> openBefore = openUntold(found, now);
    const bool wasNewsTold = isNewsTold();
    const bool wasKept = isKept(found);

    QList<Wait> seen;
    QList<qint64> handled;
    bool archived = found.archived;
    Time unarchivedAt = found.unarchivedAt;
    Store::Seen look;
    found.attention = next;
    try {
        Store::Transaction transaction(m_store);
        const qint64 number = m_store.nextMarkNumber();
        for (auto it = found.attention.begin(); it != found.attention.end(); ++it) {
            if (old.value(it.key()) == it.value())
                continue;
            it->changed = number;
            m_store.setAttention(id, it.key(), it.value());
        }
        // Its clock starts again, as when I bring it back from the archive: the next tick would
        // archive a session that was held for long.
        if (wasKept && !isKept(found) && !found.archived) {
            unarchivedAt = std::max(unarchivedAt, at);
            m_store.setArchived(id, false, unarchivedAt);
        }
        // The clocks archived it only as this collector did not know yet that I keep it.
        const bool isByHand =
            found.marks.archived && found.timeline.session().lastEventAt <= found.marks.archivedAt;
        if (found.archived && !isByHand && !wasKept && isKept(found) && !isToArchive(found, at)) {
            archived = false;
            m_store.setArchived(id, archived, unarchivedAt);
        }
        // Kept from now on, it is not stale any more, and what it waited for then is old news.
        seen = openUntold(found, now);
        seen.removeIf([&](const Wait &wait) { return openBefore.contains(wait); });
        if (isOtherWait || archived != found.archived) {
            // Also of one that is stale as soon as I do not keep it any more.
            const QList<Wait> toldAfter = untoldWaits(found, now);
            for (const Wait &wait : openBefore) {
                const bool isLeft =
                    toldAfter.contains(wait) && (toldBefore.contains(wait) || isLater(wait));
                if (!isLeft || archived != found.archived)
                    seen.append(wait);
            }
        }
        if (isNewLevel) {
            // A turn that finished between the moment when I set the level elsewhere and now was
            // told there. The level is over here too when nobody will tell of it any more.
            const auto finish = found.timeline.finish();
            if (const std::optional<Wait> past = pastFinish(found))
                seen.append(*past);
            else if (finish && finish->at > said.knownUntil && (archived || isStale(found, now)))
                seen.append(waitFor(*finish));
            if (news && !(wasNewsTold && isNewsTold()))
                m_toldStatuses.remember(id, news->kind, news->subject, now);
            const bool leavesOutOpen = levelOf(found).leavesOutOpen();
            const QList<Wait> waits =
                openWaits(found.timeline.session(), found.timeline.stateEventId());
            const auto isOfLater = [&](const Notice &notice) {
                return std::ranges::any_of(waits, [&](const Wait &wait) {
                    return wait.id == notice.waitEventId && isLater(wait);
                });
            };
            QList<qint64> silenced;
            const QList<Notice> open = m_store.openNoticesOf(id);
            for (const Notice &notice : open) {
                if (noticeWay(found, notice.kind) == NoticeWay::Silent ||
                    (leavesOutOpen && waitNoticeKinds().contains(notice.kind) &&
                     !isOfLater(notice)))
                    silenced.append(notice.id);
            }
            handled = m_store.handleNotices(silenced);
        }
        storeTold(id, seen);
        // Only by hand here: from the other collector it comes as a mark of its own.
        look = storeSeen(id, found.seen, seenUntil, now, true);
        transaction.commit();
    } catch (...) {
        found.attention = old;
        throw;
    }
    countAsTold(found, seen);
    found.seen = look;
    found.archived = archived;
    found.unarchivedAt = unarchivedAt;
    noteClock(found, now);
    emit sessionsChanged({id});
    if (!handled.isEmpty())
        emit noticesHandled(handled);
}

bool Board::isOf(const Member &member, const QString &machine)
{
    // A machine is paired under its name as toShownName() makes it, and names itself so in events.
    return !machine.isEmpty() && toShownName(member.timeline.session().machine) == machine;
}

// The marks of `kinds` (Store::Marks::Kind) that the session has.
QList<SessionMark> Board::marksOf(const QString &id, const Member &member, int kinds)
{
    QList<SessionMark> marks;
    const Store::Marks &made = member.marks;
    if ((kinds & Store::Marks::Archive) != 0 && isSet(made.archivedAt)) {
        marks.append(
            {id, SessionMark::Kind::Archived, made.archived, std::nullopt, made.archivedAt});
    }
    if ((kinds & Store::Marks::Category) != 0 && isSet(made.categoryAt)) {
        const std::optional<qint64> category =
            member.isCategoryManual ? std::optional(member.categoryId) : std::nullopt;
        marks.append({id, SessionMark::Kind::Category, false, category, made.categoryAt});
    }
    return marks;
}

// Of a level or a switch, by the name of its row, also one that is not in the table.
SessionMark Board::markOf(const QString &id, const QString &name, const Store::Attention &said)
{
    const bool isLevel = name == Store::Attention::kLevel;
    SessionMark mark{id, isLevel ? SessionMark::Kind::Attention : SessionMark::Kind::Switch, false,
                     std::nullopt, said.setAt};
    if (!isLevel) {
        mark.id = name;
        mark.isOn = said.value == Store::Attention::kOn;
        return mark;
    }
    mark.id = said.value;
    mark.note = said.note;
    mark.since = said.since;
    mark.wait = said.wait;
    mark.knownUntil = said.knownUntil;
    return mark;
}

SessionMark Board::markOf(const QString &id, const Store::Seen &seen)
{
    SessionMark mark{id, SessionMark::Kind::Seen, false, std::nullopt, seen.at};
    mark.seenUntil = seen.until;
    return mark;
}

SessionMark Board::markOf(const QString &id, const Store::Title &title)
{
    SessionMark mark{id, SessionMark::Kind::Title, false, std::nullopt, title.at};
    mark.title = title.text;
    return mark;
}

Board::MarksPage Board::marksAfter(qint64 since, const QString &machine) const
{
    MarksPage page;
    for (const auto &[id, member] : m_members) {
        if (!isOf(member, machine))
            continue;
        if (member.marks.changed > since)
            page.marks += marksOf(id, member, Store::Marks::Archive | Store::Marks::Category);
        if (member.seen.changed > since)
            page.marks.append(markOf(id, member.seen));
        if (member.title.changed > since)
            page.marks.append(markOf(id, member.title));
        for (const auto &[name, said] : member.attention.asKeyValueRange()) {
            if (said.changed > since)
                page.marks.append(markOf(id, name, said));
        }
    }
    page.newest = m_store.newestMarkNumber();
    return page;
}

QStringList Board::takeSecondaryMarks(const QList<SessionMark> &marks, const QString &machine)
{
    return applyMarks(marks, machine, Tie::KeepOwn);
}

void Board::takePrimaryMarks(const QList<SessionMark> &marks, qint64 newest, const QString &machine)
{
    // Those of another computer of the same name stay as they are here, as they are never sent.
    QList<SessionMark> own;
    std::ranges::copy_if(marks, std::back_inserter(own), [this](const SessionMark &mark) {
        const auto found = m_members.find(mark.session);
        return found == m_members.end() || !found->second.isOtherComputers;
    });
    applyMarks(own, machine, Tie::TakeTheirs);
    // Last: what a crash left undone is asked for again.
    m_store.setMarksFetched(newest);
}

// Each mark does what it would have done at its time: an archive leaves a session that has had an
// event since as it is, and bringing one back starts its clock at that time.
//
// How far I have seen a session is the later of the two on both sides, so any order of exchange
// ends the same. Only a side that is behind is sent the other's time, and once: the secondary when
// it sent an earlier one, with the next GET /marks, and the primary when it gave an earlier one,
// with the next POST /marks. What is taken is not sent back, so it ends there.
QStringList Board::applyMarks(const QList<SessionMark> &marks, const QString &machine, Tie tie)
{
    struct Change {
        Store::Marks marks;
        bool archived = false;
        Time unarchivedAt{};
        bool isCategoryManual = false;
        qint64 categoryId = 0;
        // On a primary, a secondary's mark did not count, and its own differs: it goes to the
        // secondary again with the next GET /marks, so that both end the same.
        bool isToTell = false;
        Store::Seen seen{};
        bool isSeenToTell = false; // the same of what I have seen
        Store::Title title{};
        bool isTitleToTell = false; // and of its title
    };
    const Time time = now();
    QStringList unknown; // in the order of the marks
    QSet<QString> isUnknown;
    std::map<QString, Change> changes;
    QList<SessionMark> attention;
    for (const SessionMark &mark : marks) {
        const auto found = m_members.find(mark.session);
        if (found == m_members.end()) {
            if (!isUnknown.contains(mark.session)) {
                isUnknown.insert(mark.session);
                unknown.append(mark.session);
            }
            continue;
        }
        const Member &member = found->second;
        if (!isOf(member, machine))
            continue;
        if (mark.kind == SessionMark::Kind::Attention || mark.kind == SessionMark::Kind::Switch) {
            attention.append(mark);
            continue;
        }
        Change &change = changes
                             .try_emplace(mark.session,
                                          Change{member.marks, member.archived, member.unarchivedAt,
                                                 member.isCategoryManual, member.categoryId, false,
                                                 member.seen, false, member.title, false})
                             .first->second;
        if (mark.kind == SessionMark::Kind::Seen) {
            // From a clock that is far ahead: the session's events have other times here, and it
            // would hide what is yet to happen.
            if (mark.seenUntil > time + kClockAhead)
                continue;
            if (mark.seenUntil > change.seen.until) {
                change.seen.until = mark.seenUntil;
                change.seen.at = mark.at;
                change.seen.isUnsent = false;
            } else if (mark.seenUntil < change.seen.until) {
                if (tie == Tie::KeepOwn)
                    change.isSeenToTell = true;
                else
                    change.seen.isUnsent = true;
            } else if (tie == Tie::TakeTheirs) {
                change.seen.isUnsent = false; // the primary has it already
            }
            continue;
        }
        if (mark.kind == SessionMark::Kind::Title) {
            Store::Title &title = change.title;
            const bool isSame = mark.at == title.at && mark.title == title.text;
            if (isSame) {
                if (tie == Tie::TakeTheirs)
                    title.isUnsent = false; // the primary has it already
            } else if (mark.at > title.at || (mark.at == title.at && tie == Tie::TakeTheirs)) {
                title = {mark.title, mark.at, title.changed, false};
                change.isTitleToTell = true; // to one that asks for all marks
            } else if (tie == Tie::KeepOwn) {
                change.isTitleToTell = true;
            }
            continue;
        }
        const bool isArchive = mark.kind == SessionMark::Kind::Archived;
        const Time own = isArchive ? change.marks.archivedAt : change.marks.categoryAt;
        // Not by comparing optionals, which gcc 13 at -O3 takes for one read empty.
        const bool isOtherCategory =
            mark.category.has_value() != change.isCategoryManual ||
            (change.isCategoryManual && mark.category.value_or(0) != change.categoryId);
        const bool saysOther = isArchive ? mark.archived != change.marks.archived : isOtherCategory;
        if (isSet(own) && (mark.at < own || (mark.at == own && tie == Tie::KeepOwn))) {
            change.isToTell |= tie == Tie::KeepOwn && saysOther;
            continue;
        }
        // Taken again, as after an upgrade: it did what it did then.
        if (isSet(own) && mark.at == own && !saysOther) {
            change.marks.unsent &= isArchive ? ~Store::Marks::Archive : ~Store::Marks::Category;
            continue;
        }
        if (isArchive) {
            change.marks.archived = mark.archived;
            change.marks.archivedAt = mark.at;
            change.marks.unsent &= ~Store::Marks::Archive;
            if (!mark.archived) {
                change.archived = false;
                change.unarchivedAt = std::max(change.unarchivedAt, mark.at);
            } else if (member.timeline.session().lastEventAt <= mark.at) {
                change.archived = true;
            }
            continue;
        }
        // A category that was deleted here meanwhile.
        if (mark.category.value_or(0) != 0 && !knowsCategory(*mark.category))
            continue;
        change.marks.categoryAt = mark.at;
        change.marks.unsent &= ~Store::Marks::Category;
        change.isCategoryManual = mark.category.has_value();
        change.categoryId = mark.category.value_or(0);
    }

    QSet<QString> changed;
    bool hasNewTitle = false;
    std::map<QString, QList<Wait>> seen;
    {
        Store::Transaction transaction(m_store);
        for (auto &[id, change] : changes) {
            const Member &member = m_members.at(id);
            if (change.isSeenToTell)
                change.seen.changed = m_store.nextMarkNumber();
            if (change.seen != member.seen)
                m_store.setSeen(id, change.seen);
            if (change.isTitleToTell)
                change.title.changed = m_store.nextMarkNumber();
            if (change.title != member.title)
                m_store.setTitle(id, change.title);
            // A tie taken from the primary can change the category alone.
            if (!change.isToTell && change.marks == member.marks &&
                change.archived == member.archived && change.unarchivedAt == member.unarchivedAt &&
                change.isCategoryManual == member.isCategoryManual &&
                change.categoryId == member.categoryId)
                continue;
            change.marks.changed = m_store.nextMarkNumber();
            m_store.setMarks(id, change.marks);
            if (change.archived != member.archived || change.unarchivedAt != member.unarchivedAt)
                m_store.setArchived(id, change.archived, change.unarchivedAt);
            if (change.isCategoryManual != member.isCategoryManual ||
                change.categoryId != member.categoryId)
                m_store.setSessionCategory(id, change.isCategoryManual, change.categoryId);
            // As by hand: who brought it back has seen what it waits for.
            if (member.archived && !change.archived) {
                seen[id] = untoldWaits(member, time);
                storeTold(id, seen[id]);
            }
            changed.insert(id);
        }
        transaction.commit();
    }
    for (const auto &[id, change] : changes) {
        Member &member = m_members.at(id);
        member.seen = change.seen;
        const bool isRetitled = change.title.text != member.title.text;
        hasNewTitle |= isRetitled;
        member.title = change.title;
        if (!changed.contains(id)) {
            if (noteClock(member, time) || isRetitled)
                changed.insert(id);
            continue;
        }
        member.marks = change.marks;
        member.archived = change.archived;
        member.unarchivedAt = change.unarchivedAt;
        member.isCategoryManual = change.isCategoryManual;
        member.categoryId = change.categoryId;
        if (const auto waits = seen.find(id); waits != seen.end())
            countAsTold(member, waits->second);
        noteClock(member, time);
    }
    if (!changed.isEmpty())
        emit sessionsChanged(changed);
    if (hasNewTitle)
        emit activityChanged();
    // After the archive, which can be of the same session.
    if (!attention.isEmpty())
        settle(time);
    for (const SessionMark &mark : std::as_const(attention))
        applyAttention(mark, tie, time);
    return unknown;
}

void Board::applyAttention(const SessionMark &mark, Tie tie, Time now)
{
    Member &found = member(mark.session);
    const bool isLevel = mark.kind == SessionMark::Kind::Attention;
    const QString name = isLevel ? Store::Attention::kLevel : mark.id;
    // No switch has that name, which is the level's.
    if (!isLevel && name == Store::Attention::kLevel)
        return;
    if (!isLevel && !found.attention.contains(name) && found.attention.size() >= kMaxAttentionRows)
        return;
    Store::Attention next;
    next.setAt = mark.at;
    if (isLevel) {
        next.value = mark.id;
        next.note = cleanName(mark.note.simplified(), SessionAttention::kMaxNote);
        next.since = mark.since;
        next.wait = mark.wait;
        next.knownUntil = mark.knownUntil;
    } else {
        next.value = mark.isOn ? Store::Attention::kOn : Store::Attention::kOff;
        next.since = mark.at;
    }
    const Store::Attention own = found.attention.value(name);
    const bool isSame =
        isSet(own.setAt) && markOf(mark.session, name, own) == markOf(mark.session, name, next);
    if (isSame || mark.at < own.setAt || (mark.at == own.setAt && tie == Tie::KeepOwn)) {
        Store::Attention kept = own;
        // The primary has the same. Else it gives its own again, so that both end the same.
        if (isSame && tie == Tie::TakeTheirs)
            kept.isUnsent = false;
        const bool isToTell = !isSame && tie == Tie::KeepOwn;
        if (!isToTell && kept == own)
            return;
        Store::Transaction transaction(m_store);
        if (isToTell)
            kept.changed = m_store.nextMarkNumber();
        m_store.setAttention(mark.session, name, kept);
        transaction.commit();
        found.attention.insert(name, kept);
        return;
    }
    AttentionRows rows = found.attention;
    rows.insert(name, next);
    changeAttention(mark.session, found, rows, now, mark.at);
}

QList<SessionMark> Board::pendingMarks(const QString &machine)
{
    const Time oldest = now() - kMarkWait;
    QList<SessionMark> pending;
    std::map<QString, Store::Marks> expired;
    for (const auto &[id, member] : m_members) {
        Store::Marks marks = member.marks;
        if (marks.archivedAt < oldest)
            marks.unsent &= ~Store::Marks::Archive;
        if (marks.categoryAt < oldest)
            marks.unsent &= ~Store::Marks::Category;
        if (marks.unsent != member.marks.unsent)
            expired.emplace(id, marks);
        // Never those of another computer, whatever its name (docs/one-app.md, "A secondary for
        // other computers").
        if (!isOf(member, machine) || member.isOtherComputers)
            continue;
        pending += marksOf(id, member, marks.unsent);
        if (member.seen.isUnsent)
            pending.append(markOf(id, member.seen));
        if (member.title.isUnsent)
            pending.append(markOf(id, member.title));
        for (const auto &[name, said] : member.attention.asKeyValueRange()) {
            if (said.isUnsent)
                pending.append(markOf(id, name, said));
        }
    }
    if (!expired.empty()) {
        Store::Transaction transaction(m_store);
        for (const auto &[id, marks] : expired)
            m_store.setMarks(id, marks);
        transaction.commit();
        for (const auto &[id, marks] : expired)
            m_members.at(id).marks = marks;
    }
    return pending;
}

void Board::acknowledgeMarks(const QList<SessionMark> &sent, const QStringList &unknown)
{
    const Time oldest = now() - kMarkWait;
    std::map<QString, Store::Marks> taken;
    std::map<QString, AttentionRows> takenAttention;
    std::map<QString, Store::Seen> takenSeen;
    std::map<QString, Store::Title> takenTitles;
    for (const SessionMark &mark : sent) {
        const auto found = m_members.find(mark.session);
        if (found == m_members.end() || (unknown.contains(mark.session) && mark.at >= oldest))
            continue;
        const Member &member = found->second;
        if (mark.kind == SessionMark::Kind::Seen) {
            if (member.seen.isUnsent && markOf(mark.session, member.seen) == mark) {
                Store::Seen seen = member.seen;
                seen.isUnsent = false;
                takenSeen.insert_or_assign(mark.session, seen);
            }
            continue;
        }
        if (mark.kind == SessionMark::Kind::Title) {
            if (member.title.isUnsent && markOf(mark.session, member.title) == mark) {
                Store::Title title = member.title;
                title.isUnsent = false;
                takenTitles.insert_or_assign(mark.session, title);
            }
            continue;
        }
        if (mark.kind == SessionMark::Kind::Attention || mark.kind == SessionMark::Kind::Switch) {
            const QString name =
                mark.kind == SessionMark::Kind::Attention ? Store::Attention::kLevel : mark.id;
            Store::Attention said = member.attention.value(name);
            if (said.isUnsent && markOf(mark.session, name, said) == mark) {
                said.isUnsent = false;
                takenAttention[mark.session].insert(name, said);
            }
            continue;
        }
        Store::Marks &marks = taken.try_emplace(mark.session, member.marks).first->second;
        // Only what was sent: one made since goes too.
        const bool isArchive = mark.kind == SessionMark::Kind::Archived;
        if (!marksOf(mark.session, member,
                     isArchive ? Store::Marks::Archive : Store::Marks::Category)
                 .contains(mark))
            continue;
        marks.unsent &= isArchive ? ~Store::Marks::Archive : ~Store::Marks::Category;
    }
    std::erase_if(taken, [this](const auto &entry) {
        return entry.second == m_members.at(entry.first).marks;
    });
    if (taken.empty() && takenAttention.empty() && takenSeen.empty() && takenTitles.empty())
        return;
    Store::Transaction transaction(m_store);
    for (const auto &[id, marks] : taken)
        m_store.setMarks(id, marks);
    for (const auto &[id, rows] : takenAttention) {
        for (const auto &[name, said] : rows.asKeyValueRange())
            m_store.setAttention(id, name, said);
    }
    for (const auto &[id, seen] : takenSeen)
        m_store.setSeen(id, seen);
    for (const auto &[id, title] : takenTitles)
        m_store.setTitle(id, title);
    transaction.commit();
    for (const auto &[id, marks] : taken)
        m_members.at(id).marks = marks;
    for (const auto &[id, seen] : takenSeen)
        m_members.at(id).seen = seen;
    for (const auto &[id, title] : takenTitles)
        m_members.at(id).title = title;
    for (const auto &[id, rows] : takenAttention)
        m_members.at(id).attention.insert(rows);
}

bool Board::knowsCategory(qint64 id) const
{
    return std::ranges::any_of(m_categories.categories,
                               [id](const Category &category) { return category.id == id; });
}

void Board::requireCategory(qint64 id) const
{
    if (!knowsCategory(id))
        throw RequestError(RequestError::Kind::Invalid, u"no category %1"_s.arg(id));
}

QString Board::cleanCategoryName(const QString &name, qint64 ownId) const
{
    const QString clean = cleanName(name.simplified(), kMaxCategoryName + 1);
    if (clean.isEmpty())
        throw RequestError(RequestError::Kind::Invalid, u"the name is empty"_s);
    if (clean != cleanName(clean, kMaxCategoryName)) {
        throw RequestError(RequestError::Kind::Invalid,
                           u"the name has over %1 characters"_s.arg(kMaxCategoryName));
    }
    for (const Category &category : m_categories.categories) {
        if (category.id != ownId && category.name.compare(clean, Qt::CaseInsensitive) == 0) {
            throw RequestError(RequestError::Kind::Conflict,
                               u"there is a category \"%1\""_s.arg(category.name));
        }
    }
    return clean;
}

// Makes a change to the categories in the store, and tells which sessions it gave another one.
template <typename Change>
void Board::changeCategories(Change change)
{
    std::map<QString, SessionCategory> before;
    for (const auto &[id, member] : m_members)
        before.emplace(id, categoryOf(member));
    change();
    m_categories = m_store.categories();
    QSet<QString> changed;
    for (const auto &[id, member] : m_members) {
        if (categoryOf(member) != before.at(id))
            changed.insert(id);
    }
    emit categoriesChanged();
    if (!changed.isEmpty())
        emit sessionsChanged(changed);
}

Category Board::addCategory(const QString &name, const QString &color)
{
    Category category{0, cleanCategoryName(name, 0),
                      color.isEmpty() ? unusedColor(m_categories.categories) : cleanColor(color)};
    changeCategories([&] { category.id = m_store.addCategory(category.name, category.color); });
    return category;
}

Category Board::updateCategory(qint64 id, const std::optional<QString> &name,
                               const std::optional<QString> &color)
{
    for (Category category : std::as_const(m_categories.categories)) {
        if (category.id != id)
            continue;
        if (name)
            category.name = cleanCategoryName(*name, id);
        if (color)
            category.color = cleanColor(*color);
        changeCategories([&] { m_store.updateCategory(category); });
        return category;
    }
    throw RequestError(RequestError::Kind::NotFound, u"no category %1"_s.arg(id));
}

void Board::deleteCategory(qint64 id)
{
    try {
        requireCategory(id);
    } catch (const RequestError &error) {
        throw RequestError(RequestError::Kind::NotFound, error.message());
    }
    changeCategories([&] {
        m_store.deleteCategory(id);
        for (auto &[sessionId, member] : m_members) {
            if (member.categoryId == id) {
                member.categoryId = 0;
                member.isCategoryManual = false;
            }
        }
    });
}

void Board::orderCategories(const QList<qint64> &ids)
{
    QList<qint64> known;
    for (const Category &category : std::as_const(m_categories.categories))
        known.append(category.id);
    if (!std::is_permutation(known.begin(), known.end(), ids.begin(), ids.end()))
        throw RequestError(RequestError::Kind::Invalid,
                           u"the order does not name every category once"_s);
    changeCategories([&] { m_store.orderCategories(ids); });
}

void Board::setProjectCategory(const QString &project, qint64 categoryId)
{
    if (project.trimmed().isEmpty())
        throw RequestError(RequestError::Kind::Invalid, u"the project is empty"_s);
    if (categoryId != 0)
        requireCategory(categoryId);
    changeCategories([&] { m_store.setProjectCategory(project, categoryId); });
}

void Board::takeCopy(const Categories &categories, const QHash<QString, QString> &accountNames,
                     const PillLooks &looks, const QString &from,
                     const std::function<void()> &inTransaction)
{
    const bool isSamePrimary = m_store.categoriesFrom() == from;
    const auto copiedId = [&](qint64 ownId) -> qint64 {
        const auto own = std::ranges::find(m_categories.categories, ownId, &Category::id);
        for (const Category &copied : categories.categories) {
            if (isSamePrimary ? copied.id == ownId
                              : own != m_categories.categories.end() &&
                                    copied.name.compare(own->name, Qt::CaseInsensitive) == 0)
                return copied.id;
        }
        return 0;
    };
    // Those that a session was given by hand, and keeps; 0 for none, then it follows its project.
    std::map<QString, qint64> kept;
    for (const auto &[id, member] : m_members) {
        if (member.isCategoryManual && member.categoryId != 0)
            kept.emplace(id, copiedId(member.categoryId));
    }
    std::map<QString, SessionCategory> before;
    for (const auto &[id, member] : m_members)
        before.emplace(id, categoryOf(member));
    // A mark of a category that is gone cannot count on the primary either: it is not sent. This
    // changes no mark, and makes none (docs/protocol.md, "Marks").
    std::map<QString, Store::Marks> unsent;
    for (const auto &[id, category] : kept) {
        const Store::Marks &marks = m_members.at(id).marks;
        if (category == 0 && (marks.unsent & Store::Marks::Category) != 0) {
            Store::Marks left = marks;
            left.unsent &= ~Store::Marks::Category;
            unsent.emplace(id, left);
        }
    }
    const std::map<QString, Store::Seen> seen =
        isSamePrimary ? std::map<QString, Store::Seen>() : seenToSendAnew();
    {
        Store::Transaction transaction(m_store);
        m_store.replaceCopied(categories, accountNames, looks);
        for (const auto &[id, category] : kept) {
            if (category != 0)
                m_store.setSessionCategory(id, true, category);
        }
        for (const auto &[id, marks] : unsent)
            m_store.setMarks(id, marks);
        for (const auto &[id, look] : seen)
            m_store.setSeen(id, look);
        // The numbers of GET /marks are another primary's.
        if (!isSamePrimary)
            m_store.setMarksFetched(0);
        m_store.setCategoriesFrom(from);
        inTransaction();
        transaction.commit();
    }
    for (const auto &[id, category] : kept) {
        Member &member = m_members.at(id);
        member.categoryId = category;
        member.isCategoryManual = category != 0;
    }
    for (const auto &[id, marks] : unsent)
        m_members.at(id).marks = marks;
    for (const auto &[id, look] : seen)
        m_members.at(id).seen = look;
    m_categories = m_store.categories();
    QHash<QString, QString> names = m_store.accountNames();
    const bool isRenamed = names != m_accountNames;
    m_accountNames = std::move(names);
    const bool hasNewLooks = std::exchange(m_looks, looks) != looks;
    QSet<QString> changed;
    for (const auto &[id, member] : m_members) {
        if (categoryOf(member) != before.at(id) ||
            (isRenamed && !member.timeline.session().accountId.isEmpty()))
            changed.insert(id);
    }
    emit categoriesChanged();
    if (isRenamed)
        emit accountNamesChanged();
    if (hasNewLooks)
        emit looksChanged();
    if (!changed.isEmpty())
        emit sessionsChanged(changed);
    if (isRenamed)
        emit activityChanged(); // its entries name the accounts
}

void Board::followCopy(const QString &from, const QString &to)
{
    const std::map<QString, Store::Seen> seen = seenToSendAnew();
    Store::Transaction transaction(m_store);
    if (m_store.categoriesFrom() == from)
        m_store.setCategoriesFrom(to);
    m_store.setMarksFetched(0);
    for (const auto &[id, look] : seen)
        m_store.setSeen(id, look);
    transaction.commit();
    for (const auto &[id, look] : seen)
        m_members.at(id).seen = look;
}

bool Board::leaveCopy()
{
    if (m_store.categoriesFrom().isEmpty() && m_store.marksFetched() == 0)
        return false;
    Store::Transaction transaction(m_store);
    m_store.setCategoriesFrom({});
    m_store.setMarksFetched(0);
    m_store.forgetUnsentMarks();
    transaction.commit();
    for (auto &[id, member] : m_members) {
        member.marks.unsent = 0;
        member.seen.isUnsent = false;
        for (Store::Attention &said : member.attention)
            said.isUnsent = false;
    }
    return true;
}

QList<Account> Board::accounts() const
{
    struct Found {
        Account account;
        Time last{};
    };
    std::map<QString, Found> found;
    for (const auto &[id, member] : m_members) {
        const Session &session = member.timeline.session();
        if (session.accountId.isEmpty())
            continue;
        Found &one = found[session.accountId];
        one.account.id = session.accountId;
        one.account.agent = session.agent;
        one.account.name = m_accountNames.value(session.accountId);
        one.last = std::max(one.last, session.lastEventAt);
        const Account::Place place{session.machine, session.accountPlace};
        if (!one.account.places.contains(place))
            one.account.places.append(place);
    }
    std::vector<Found> sorted;
    for (auto &[id, one] : found) {
        std::sort(one.account.places.begin(), one.account.places.end(),
                  [](const Account::Place &a, const Account::Place &b) {
                      return std::tie(a.machine, a.place) < std::tie(b.machine, b.place);
                  });
        sorted.push_back(std::move(one));
    }
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const Found &a, const Found &b) { return a.last > b.last; });
    QList<Account> accounts;
    for (const Found &one : sorted)
        accounts.append(one.account);
    return accounts;
}

void Board::setAccountName(const QString &id, const QString &name)
{
    QSet<QString> sessions;
    for (const auto &[sessionId, member] : m_members) {
        if (!id.isEmpty() && member.timeline.session().accountId == id)
            sessions.insert(sessionId);
    }
    if (sessions.isEmpty())
        throw RequestError(RequestError::Kind::NotFound, u"no account \"%1\""_s.arg(id));
    const QString clean = cleanName(name.simplified(), kMaxAccountName + 1);
    if (clean != cleanName(clean, kMaxAccountName)) {
        throw RequestError(RequestError::Kind::Invalid,
                           u"the name has over %1 characters"_s.arg(kMaxAccountName));
    }
    if (m_accountNames.value(id) == clean)
        return;
    m_store.setAccountName(id, clean);
    if (clean.isEmpty())
        m_accountNames.remove(id);
    else
        m_accountNames.insert(id, clean);
    emit accountNamesChanged();
    emit sessionsChanged(sessions);
    emit activityChanged(); // its entries name the account
}

void Board::setLook(const ChosenLook &chosen)
{
    PillLooks looks = m_looks;
    PillLook look = chosen.look;
    // A program that does not know images sends only the ID, as of a pill whose text it changes.
    if (PillLook::isImageId(look.icon) && look.image.isEmpty()) {
        look.image = m_looks.imageOf(look.icon);
        if (look.image.isEmpty())
            throw RequestError(RequestError::Kind::Invalid, u"there is no such image"_s);
    }
    looks.set(chosen.field, chosen.value, look);
    if (looks == m_looks)
        return;
    if (looks.size() > PillLooks::kMost) {
        throw RequestError(RequestError::Kind::Invalid,
                           u"there are %1 looks already"_s.arg(PillLooks::kMost));
    }
    if (looks.imageBytes() > PillLooks::kMostImages && looks.imageBytes() > m_looks.imageBytes()) {
        throw RequestError(
            RequestError::Kind::Invalid,
            u"the images of all pills would have over %1 bytes"_s.arg(PillLooks::kMostImages));
    }
    m_store.setLooks(looks);
    m_looks = std::move(looks);
    emit looksChanged();
}

// The newest `limit` of `places` that are older than `before`.
ActivityPage Board::pageOf(QList<Place> &places, const QString &before, int limit) const
{
    if (!before.isEmpty()) {
        const qsizetype firstDot = before.indexOf(u'.');
        const qsizetype secondDot = before.indexOf(u'.', firstDot + 1);
        bool hasTime = false;
        bool hasNumber = false;
        const Time time{
            std::chrono::milliseconds(before.first(qMax(firstDot, 0)).toLongLong(&hasTime))};
        const quint32 number =
            QStringView(before).mid(firstDot + 1, secondDot - firstDot - 1).toUInt(&hasNumber);
        if (firstDot < 0 || secondDot < 0 || !hasTime || !hasNumber)
            throw RequestError(RequestError::Kind::Invalid, u"\"before\" is not a cursor"_s);
        const auto end = std::tuple(time, before.sliced(secondDot + 1), number);
        places.removeIf([&end](const Place &place) { return place.key() >= end; });
    }
    const qsizetype count = qMin<qsizetype>(places.size(), limit);
    std::partial_sort(places.begin(), places.begin() + count, places.end(),
                      [](const Place &a, const Place &b) { return a.key() > b.key(); });

    ActivityPage page;
    page.logStart = m_logStart;
    for (qsizetype i = 0; i < count; ++i) {
        const Place &place = places.at(i);
        const Session &session = place.member->timeline.session();
        Activity activity;
        activity.cursor = place.cursor();
        activity.time = place.entry->time;
        activity.kind = place.entry->kind;
        activity.state = place.entry->state;
        activity.isInferred = place.entry->isInferred;
        activity.from = place.entry->from;
        activity.isMyPrompt = place.entry->isMyPrompt;
        activity.summary = place.entry->summary;
        activity.summarySource = place.entry->summarySource;
        activity.detail = place.entry->detail;
        activity.question = place.entry->question;
        activity.reason = place.entry->reason;
        activity.failure = place.entry->failure;
        activity.tool = place.entry->tool;
        activity.steps = place.entry->steps;
        activity.pull = place.entry->pull;
        activity.repo = place.entry->repo;
        activity.tag = place.entry->tag;
        activity.status = place.entry->status;
        activity.subagents = place.entry->subagents;
        activity.waitPr = place.entry->waitPr;
        activity.background = place.entry->background;
        activity.sessionId = session.id;
        activity.title = titleOf(*place.member);
        activity.project = session.project;
        activity.machine = session.machine;
        activity.account = accountOf(*place.member);
        page.entries.append(activity);
    }
    if (count < places.size() && count > 0)
        page.more = page.entries.last().cursor;
    return page;
}

ActivityPage Board::activity(const QString &before, int limit, const SessionFilter &filter,
                             std::optional<ActivityKind> kind, bool hasDetails)
{
    const Time time = now();
    settle(time);
    const Time oldest = filter.maxAge.count() > 0 ? time - filter.maxAge : kNoTime;
    QList<Place> places;
    for (const auto &[id, member] : m_members) {
        // Its start and end say nothing.
        if (endedEmpty(member.timeline.session(), member.unarchivedAt))
            continue;
        const Session session = filterable(member, filter, time);
        const auto add = [&](const auto &entries) {
            for (const SessionTimeline::Entry &entry : entries) {
                const bool isAsked =
                    kind ? entry.kind == *kind : hasDetails || !isDetail(entry.kind);
                if (isAsked && entry.time >= oldest && filter.matches(session, entry.asOf, time))
                    places.append({&entry, &member});
            }
        };
        add(member.timeline.entries());
        add(member.notices);
    }
    return pageOf(places, before, limit);
}

SessionHistory Board::history(const QString &sessionId, const QString &before, int limit,
                              bool hasDetails)
{
    const Time time = now();
    settle(time);
    const Member &found = member(sessionId);
    QList<Place> places;
    for (const SessionTimeline::Entry &entry : found.timeline.entries()) {
        if (hasDetails || !isDetail(entry.kind))
            places.append({&entry, &found});
    }
    for (const SessionTimeline::Entry &entry : found.notices)
        places.append({&entry, &found});

    SessionHistory history;
    history.page = pageOf(places, before, limit);
    const Time start = found.timeline.session().startedAt;
    history.startIsCut = isSet(start) && start < m_logStart;
    // Only the days that can have something, from the newest: the clock of a machine can have been
    // decades behind, and the log can be kept forever.
    QDate looked = dateOf(time).addDays(1); // the last day that was looked at
    const std::vector<SessionTimeline::Span> spans = found.timeline.activeSpans(time, kQuietDays);
    for (auto span = spans.rbegin(); span != spans.rend(); ++span) {
        const QDate first = dateOf(span->from);
        for (QDate day = std::min(dateOf(span->to), looked.addDays(-1));
             day >= first && history.days.size() < kMaxHistoryDays; day = day.addDays(-1)) {
            looked = day;
            const WorkTimes times =
                found.timeline.timesIn(dayStart(day), qMin(dayStart(day.addDays(1)), time));
            if (!times.isEmpty())
                history.days.append({day.toString(Qt::ISODate), times});
        }
    }
    return history;
}

HoursDay Board::hours(QDate day, const SessionFilter &filter, const HoursCount &count)
{
    const Time time = now();
    settle(time);
    const QDate today = dateOf(time);
    Time first = time;
    for (const auto &[id, member] : m_members) {
        if (const Time known = member.timeline.firstKnown(); isSet(known))
            first = std::min(first, known);
    }
    if (!day.isValid())
        day = today;

    HoursDay result;
    result.day = day.toString(Qt::ISODate);
    result.today = today.toString(Qt::ISODate);
    result.firstDay = dateOf(first).toString(Qt::ISODate);
    const Time end = dayStart(day.addDays(1));
    for (Time start = hourStart(dayStart(day)); start < end && start <= time; start += 1h) {
        if (start + 1h <= first)
            continue;
        Hour next = hour(start, start + 1h, time, filter, count);
        if (next.isCurrent || !next.sessions.isEmpty())
            result.hours.prepend(next);
    }
    return result;
}

// Everything in it is as of the end of the hour, so an hour is the same whenever it is asked for,
// and a late event corrects it.
Hour Board::hour(Time start, Time end, Time now, const SessionFilter &filter,
                 const HoursCount &count) const
{
    Hour hour;
    hour.start = start;
    hour.end = end;
    hour.isCurrent = end > now;
    const Time until = std::min(end, now);
    const Rules &rules = m_settings.rules;
    for (const auto &[id, member] : m_members) {
        const SessionTimeline &timeline = member.timeline;
        const Session session = filterable(member, filter, now);
        const auto moment = timeline.momentBefore(until);
        const SessionState state = moment ? moment->state : session.state;
        if (!filter.matches(session, moment ? moment->status : statusThen(session), now))
            continue;
        const bool isOldNews =
            moment && ((rules.stale > 0ms && until - moment->lastEvent >= rules.stale) ||
                       (moment->isLatest && member.archived));

        const SessionTimeline::Entry *summary = nullptr;
        bool ended = false;
        for (const SessionTimeline::Entry &entry : timeline.entries()) {
            if (entry.time < start || entry.time >= end)
                continue;
            if (entry.kind == ActivityKind::Summary)
                summary = &entry;
            ended = ended || entry.kind == ActivityKind::End;
        }
        // The heading counts every session of the filter, whichever are listed.
        hour.ended += ended ? 1 : 0;
        if (moment && !isOldNews) {
            hour.needsInput += moment->state == SessionState::NeedsInput ? 1 : 0;
            hour.stuck += moment->stuck ? 1 : 0;
        }
        const WorkTimes times = timeline.timesIn(start, until);
        const qint64 counted = timeline.countedIn(start, until, count);
        const bool worked = counted > 0 && counted >= count.least.count();
        if (!worked && (!summary || count.list == HoursCount::List::Worked))
            continue;
        if (summary) {
            hour.lines.append({id, session.title, session.project, session.machine,
                               summary->summary, summary->time, state,
                               moment && moment->stuck && !isOldNews});
        }
        hour.workedSeconds += times.worked;
        hour.countedSeconds += counted;
        hour.sessions.append({id, session.title, session.project, session.machine, times, counted});
    }
    std::stable_sort(hour.lines.begin(), hour.lines.end(),
                     [](const DigestLine &a, const DigestLine &b) {
                         return std::tie(a.machine, a.project, b.summaryAt) <
                                std::tie(b.machine, b.project, a.summaryAt);
                     });
    std::stable_sort(hour.sessions.begin(), hour.sessions.end(),
                     [](const HourSession &a, const HourSession &b) {
                         return std::tie(a.countedSeconds, a.times.worked) >
                                std::tie(b.countedSeconds, b.times.worked);
                     });
    return hour;
}

QDate Board::dateOf(Time time) const
{
    return QDateTime::fromMSecsSinceEpoch(time.time_since_epoch().count(), m_settings.timeZone)
        .date();
}

Time Board::dayStart(QDate day) const
{
    return Time(std::chrono::milliseconds(day.startOfDay(m_settings.timeZone).toMSecsSinceEpoch()));
}

// On the collector's own clock, also where that is not a whole number of hours from UTC.
Time Board::hourStart(Time time) const
{
    const auto offset = std::chrono::seconds(m_settings.timeZone.offsetFromUtc(
        QDateTime::fromMSecsSinceEpoch(time.time_since_epoch().count(), QTimeZone::UTC)));
    return Time(std::chrono::floor<std::chrono::hours>(time + offset)) - offset;
}

Notice Board::addNotice(Notice notice)
{
    notice = storeNotice(std::move(notice));
    tellNotice(notice);
    return notice;
}

Notice Board::storeNotice(Notice notice)
{
    notice.id = m_store.addNotice(notice, mustPhonesWait());
    notice.mustClaim = mustClaim();
    return notice;
}

void Board::tellNotice(const Notice &notice)
{
    if (const auto member = m_members.find(notice.sessionId); member != m_members.end())
        addToFeed(member->second, notice);
    emit noticeAdded();
    emit activityChanged();
}

// The log does not have it: the notices are the collector's own.
void Board::addToFeed(Member &member, const Notice &notice)
{
    SessionTimeline::Entry entry{};
    // Behind the session's own entries of that time, and apart from them.
    entry.number = 0x8000'0000U | static_cast<quint32>(notice.id);
    entry.time = notice.time;
    entry.kind = ActivityKind::Notice;
    const auto moment = member.timeline.momentBefore(notice.time);
    entry.state = moment ? moment->state : member.timeline.session().state;
    entry.asOf = moment ? moment->status : statusThen(member.timeline.session());
    entry.isInferred = notice.kind == "may_need_input"_L1;
    entry.detail = notice.kind;
    entry.question = notice.question;
    entry.reason = notice.reason;
    entry.failure = notice.failure;
    entry.status = notice.status;
    member.notices.push_back(entry);
}

QList<Notice> Board::noticesAfter(qint64 id) const
{
    QList<Notice> notices = m_store.openNoticesAfter(id, now() - kNoticesFor);
    setMustClaim(notices);
    return notices;
}

void Board::handleNotices(const QList<qint64> &ids)
{
    Store::Transaction transaction(m_store);
    const QList<qint64> changed = m_store.handleNotices(ids);
    transaction.commit();
    if (!changed.isEmpty())
        emit noticesHandled(changed);
}

void Board::handleNoticesOf(const QString &sessionId)
{
    const Time time = now();
    settle(time);
    const auto found = m_members.find(sessionId);
    Store::Transaction transaction(m_store);
    const QList<qint64> changed = m_store.handleNoticesOf(sessionId);
    const Time until = found == m_members.end() ? kNoTime : shownUntil(found->second, time);
    const Store::Seen before = found == m_members.end() ? Store::Seen() : found->second.seen;
    const Store::Seen look = storeSeen(sessionId, before, until, time, true);
    transaction.commit();
    if (look != before) {
        found->second.seen = look;
        if (noteClock(found->second, time))
            emit sessionsChanged({sessionId});
    }
    if (!changed.isEmpty())
        emit noticesHandled(changed);
    if (look != before)
        emit lookMade();
}

QList<qint64> Board::handledNotices() const
{
    return m_store.handledNotices(kHandledTold);
}

std::optional<Notice> Board::notice(qint64 id) const
{
    QList<Notice> notices = m_store.notice(id, now() - kNoticesFor);
    setMustClaim(notices);
    return notices.isEmpty() ? std::nullopt : std::optional(notices.first());
}

// Not stored: it goes by the setting of now.
void Board::setMustClaim(QList<Notice> &notices) const
{
    for (Notice &notice : notices)
        notice.mustClaim = mustClaim();
}

QList<Notice> Board::phoneNoticesAfter(qint64 id) const
{
    QList<Notice> notices = m_store.phoneNoticesAfter(id, now() - kNoticesFor);
    setMustClaim(notices);
    return notices;
}

qint64 Board::newestPhoneNoticeId() const
{
    const QList<qint64> undecided = m_store.undecidedForPhones();
    return undecided.isEmpty() ? m_store.newestNoticeId() : undecided.first() - 1;
}

void Board::decidePhones(const QMap<qint64, bool> &decided)
{
    if (decided.isEmpty())
        return;
    Store::Transaction transaction(m_store);
    for (auto it = decided.cbegin(); it != decided.cend(); ++it)
        m_store.decidePhones(it.key(), it.value());
    transaction.commit();
    emit phonesDecided();
}

QList<ForgeTrouble> Board::forgeTroubles() const
{
    return m_forges ? m_forges->troubles() : QList<ForgeTrouble>();
}

void Board::tellForgeNews(const QSet<QString> &sessionIds)
{
    if (!sessionIds.isEmpty())
        emit sessionsChanged(sessionIds);
}

void Board::tick()
{
    const Time time = now();
    settle(time);
    archiveWhatIsDue(time);
    tellWhatIsDue(time);
    tellStatuses(time);
    m_usage.tick();
}

std::chrono::milliseconds Board::tickInterval() const
{
    const NoticeRules &notices = m_settings.notices;
    // The waits that come sooner have a time of their own: untilNextWait().
    std::chrono::milliseconds quarter =
        std::min(notices.afterFor(u"pr_blocked"), notices.mayNeedInputAfter) / 4;
    // The end of the grace after work shows in time too.
    if (const auto grace = m_settings.rules.prAfterWork; grace > 0ms)
        quarter = std::min<std::chrono::milliseconds>(quarter, grace / 4);
    return std::max<std::chrono::milliseconds>(std::min(m_settings.rules.tickInterval(), quarter),
                                               1s);
}

std::optional<std::chrono::milliseconds> Board::untilNextGuess() const
{
    Time next{};
    for (const auto &[id, member] : m_members) {
        const Time guess = member.timeline.nextGuess();
        if (isSet(guess) && (!isSet(next) || guess < next))
            next = guess;
    }
    return isSet(next) ? std::optional(next - now()) : std::nullopt;
}

std::optional<std::chrono::milliseconds> Board::untilNextWait() const
{
    const Time time = now();
    Time next{};
    for (const auto &[id, member] : m_members) {
        if (member.archived)
            continue;
        const QList<Wait> waits = untoldWaits(member, time);
        for (const Wait &wait : waits) {
            const Time due = wait.since + m_settings.notices.afterFor(wait.kind, wait.canWait);
            if (due > time && (!isSet(next) || due < next))
                next = due;
        }
    }
    return isSet(next) ? std::optional(next - time) : std::nullopt;
}

std::optional<std::chrono::milliseconds> Board::untilNextNews() const
{
    const Time time = now();
    const auto held = m_settings.notices.afterFor(kTurnFinished);
    const auto limit = m_settings.rules.newBadge;
    Time next{};
    for (const auto &[id, member] : m_members) {
        if (isArchived(member) || levelOf(member).hidesNews)
            continue;
        // Without a limit, more news changes nothing where there is older.
        if (limit <= 0ms && isSet(member.unseenSince))
            continue;
        const Time due = member.timeline.nextNews(member.seen.until, time, held, limit);
        if (due > time && (!isSet(next) || due < next))
            next = due;
    }
    return isSet(next) ? std::optional(next - time) : std::nullopt;
}

// What the session waits for and was not told, in the kinds that are on. A wait counts as told when
// it began no later than the last one told: a late event can show that it began earlier than it
// seemed, which makes no new wait of it.
QList<Wait> Board::untoldWaits(const Member &member, Time now) const
{
    QList<Wait> waits = openUntold(member, now);
    // Nothing is noted of what a level silences: the prompt that ends the level also ends the wait,
    // and what comes after that prompt has to be told, also when the prompt itself comes late.
    const bool isOut = isLeftOut(member, waitOf(member, now));
    const Time known = member.attention.value(Store::Attention::kLevel).knownUntil;
    waits.removeIf([&](const Wait &wait) {
        // It had finished already when I set the level, also when its event came here only later.
        const bool isOldFinish = wait.kind == kTurnFinished && wait.since <= known;
        return isOut || isOldFinish || noticeWay(member, wait.kind) != NoticeWay::Tell;
    });
    return waits;
}

QList<Wait> Board::openUntold(const Member &member, Time now) const
{
    const Session &session = member.timeline.session();
    if (!isSet(session.startedAt) || isStale(member, now))
        return {};
    QList<Wait> waits = openWaits(session, member.timeline.stateEventId());
    if (const auto finish = member.timeline.finish())
        waits.append(waitFor(*finish));
    waits.removeIf([&member](const Wait &wait) {
        return wait.since <= member.told.value(wait.kind, kNoTime);
    });
    return waits;
}

void Board::storeTold(const QString &id, const QList<Wait> &waits)
{
    for (const Wait &wait : waits)
        m_store.setTold(id, wait.kind, wait.since);
}

void Board::countAsTold(Member &member, const QList<Wait> &waits)
{
    for (const Wait &wait : waits)
        member.told.insert(wait.kind, wait.since);
}

void Board::tellWhatIsDue(Time now)
{
    bool hasNews = false;
    QSet<QString> ended; // whose level is over now that it told
    for (auto &[id, member] : m_members) {
        if (member.archived)
            continue;
        QList<Wait> due = untoldWaits(member, now);
        due.removeIf([&](const Wait &wait) {
            return now - wait.since < m_settings.notices.afterFor(wait.kind, wait.canWait);
        });
        if (due.isEmpty())
            continue;
        const Session &session = member.timeline.session();
        QList<Notice> notices;
        for (const Wait &wait : std::as_const(due)) {
            Notice notice = noticeOf(member, wait.kind, now);
            if (session.needs) {
                notice.question = session.needs->message;
                notice.reason = session.needs->reason;
            }
            if (wait.kind == "error"_L1)
                notice.failure = session.failure;
            notice.waitEventId = wait.id;
            notices.append(notice);
        }
        // Both or neither, so that a crash neither repeats a notice nor swallows one.
        Store::Transaction transaction(m_store);
        storeTold(id, due);
        for (Notice &notice : notices)
            notice.id = m_store.addNotice(notice, mustPhonesWait());
        transaction.commit();
        const AttentionLevel &level = levelOf(member);
        countAsTold(member, due);
        if (&levelOf(member) != &level)
            ended.insert(id);
        for (const Notice &notice : std::as_const(notices))
            addToFeed(member, notice);
        hasNews = true;
    }
    if (!ended.isEmpty())
        emit sessionsChanged(ended);
    if (hasNews) {
        emit noticeAdded();
        emit activityChanged();
    }
}

Notice Board::noticeOf(const Member &member, const QString &kind, Time now)
{
    const Session &session = member.timeline.session();
    Notice notice;
    notice.kind = kind;
    notice.time = now;
    notice.sessionId = session.id;
    notice.title = titleOf(member);
    notice.project = session.project;
    notice.machine = session.machine;
    return notice;
}

// Notes how the session stands now, and says whether it has to be told of. Only a change that was
// seen to happen is told: not what a forge is asked about for the first time, nor what it was last
// asked about long ago.
bool Board::isDue(Member &member, const Session &session, Time now)
{
    const auto isFresh = [now](Time time) { return isSet(time) && now - time <= kFreshStatus; };
    const std::optional<StatusNews> news = statusNews(session);
    const Time polledAt = lastPolled(session);
    std::optional<Standing> &standing = member.standing;
    if (!standing || standing->news != news) {
        // Work without a pull request is left only after a rest, which counts as a part of its
        // delay.
        const bool hasRested = session.work && session.work->kind == WorkStatus::Kind::NotLanded &&
                               session.state != SessionState::Ended;
        const std::chrono::milliseconds rest = hasRested ? kNotLandedAfter : 0min;
        const bool isNews =
            isFresh(session.lastEventAt + rest) || (standing && isFresh(standing->polledAt));
        standing = Standing{news, now - rest, polledAt, news && isNews, false};
    }
    standing->polledAt = polledAt;
    if (!standing->isToTell)
        return false;
    const NoticeRules &rules = m_settings.notices;
    // Its own notice told of the check.
    const bool isToldAlready = noticeWay(member, u"ci_failed"_s) == NoticeWay::Tell &&
                               session.work &&
                               session.work->reason == WorkStatus::Reason::ChecksFailed;
    return noticeWay(member, news->kind) == NoticeWay::Tell && !isToldAlready &&
           now - standing->since >= rules.afterFor(news->kind);
}

void Board::tellStatuses(Time now)
{
    const QStringList newKinds = std::exchange(m_newKinds, {});
    bool hasNews = false;
    for (auto &[id, member] : m_members) {
        Session session = member.timeline.session();
        const bool isOut = member.archived || !isSet(session.startedAt) || isStale(member, now);
        if (isOut && newKinds.isEmpty())
            continue;
        addStatus(session, member);
        const bool due = isDue(member, session, now);
        const std::optional<StatusNews> &news = member.standing->news;
        // What was so before its kind was on was seen, and must not come up all at once. Nor what
        // its level silences, once that has ended. Nor a merge from before the session's end, which
        // its last question hid until then.
        const bool isOld = news && (newKinds.contains(news->kind) ||
                                    (!member.standing->isSettled &&
                                     (noticeWay(member, news->kind) == NoticeWay::Silent ||
                                      hadLandedBeforeItsEnd(session, member.standing->since))));
        if (!isOld && (isOut || !due))
            continue;
        Store::Transaction transaction(m_store);
        const bool isFirst = m_toldStatuses.remember(id, news->kind, news->subject, now);
        Notice notice = noticeOf(member, news->kind, now);
        notice.status = session.work.value_or(WorkStatus());
        notice.waitEventId = news->kind + u':' + news->subject;
        if (isFirst && !isOld)
            notice.id = m_store.addNotice(notice, mustPhonesWait());
        transaction.commit();
        member.standing->isToTell = false;
        member.standing->isSettled = true;
        if (notice.id == 0)
            continue;
        addToFeed(member, notice);
        hasNews = true;
    }
    if (hasNews) {
        emit noticeAdded();
        emit activityChanged();
    }
}

bool Board::isToArchive(const Member &member, Time now) const
{
    const Rules &rules = m_settings.rules;
    const Session &session = member.timeline.session();
    const Time last = std::max(session.lastEventAt, member.unarchivedAt);
    const bool ended = rules.archiveEnded > 0ms && session.state == SessionState::Ended &&
                       now - last >= rules.archiveEnded;
    const bool idle = rules.archiveIdle > 0ms && now - last >= rules.archiveIdle;
    return ended || idle;
}

void Board::archiveWhatIsDue(Time now)
{
    QSet<QString> due;
    for (const auto &[id, member] : m_members) {
        const bool isKnown =
            isSet(member.timeline.session().lastEventAt) || isSet(member.unarchivedAt);
        if (!member.archived && isKnown && !isKept(member) && isToArchive(member, now))
            due.insert(id);
    }
    if (due.isEmpty())
        return;
    Store::Transaction transaction(m_store);
    for (const QString &id : std::as_const(due))
        m_store.setArchived(id, true, m_members.at(id).unarchivedAt);
    transaction.commit();
    for (const QString &id : std::as_const(due)) {
        Member &member = m_members.at(id);
        member.archived = true;
        noteClock(member, now);
    }
    emit sessionsChanged(due);
}

bool Board::prune()
{
    // First the events: a session that is old enough has none left then.
    return pruneEvents() || deleteOldSessions();
}

bool Board::hasMarkToSend(const Member &member, Time now)
{
    // Not that I looked at it, which would keep every session that I open for longer. The other
    // collector has archived it by the same clocks, and shows no news of it.
    const Time oldest = now - kMarkWait;
    const Store::Marks &marks = member.marks;
    return ((marks.unsent & Store::Marks::Archive) != 0 && marks.archivedAt >= oldest) ||
           ((marks.unsent & Store::Marks::Category) != 0 && marks.categoryAt >= oldest) ||
           (member.title.isUnsent && member.title.at >= oldest) ||
           std::ranges::any_of(member.attention, [oldest](const Store::Attention &said) {
               return said.isUnsent && said.setAt >= oldest;
           });
}

bool Board::isToDelete(const Member &member, Time now) const
{
    const auto keep = m_settings.rules.sessionsKeptFor();
    // Bringing it back by hand starts its clock again, as it does for the archive.
    const Time last = std::max({member.timeline.session().lastEventAt,
                                member.timeline.newestEventAt(), member.unarchivedAt});
    return keep > 0ms && isSet(last) && now - last >= keep && isArchived(member) &&
           !isKept(member) && !hasMarkToSend(member, now);
}

// Nothing is remembered of them. An event of one that is sent again is older than the log, which
// refuses it; a new one makes the session anew.
bool Board::deleteOldSessions()
{
    const Time time = now();
    QStringList due;
    for (const auto &[id, member] : m_members) {
        if (due.size() == kDeleteSessions)
            break;
        if (isToDelete(member, time))
            due.append(id);
    }
    if (!due.isEmpty()) {
        Store::Transaction transaction(m_store);
        for (const QString &id : std::as_const(due))
            m_store.deleteSession(id);
        transaction.commit();
        for (const QString &id : std::as_const(due))
            m_members.erase(id);
        m_hasDeleted = true;
    }
    if (due.size() == kDeleteSessions)
        return true;
    if (std::exchange(m_hasDeleted, false))
        emit sessionsDeleted();
    return false;
}

// What the deleted events said stays in the session's base, so that it goes on as if they were
// still there.
bool Board::pruneEvents()
{
    const auto keep = m_settings.rules.keepEvents;
    if (keep <= 0ms)
        return false;
    const Time cut = std::max(now() - keep, m_logStart);
    const QStringList ids = m_store.sessionsWithEventsBefore(cut, kPruneSessions);
    Store::Transaction transaction(m_store);
    for (const QString &id : ids) {
        const QJsonObject base = m_store.base(id);
        SessionTimeline timeline;
        if (!base.isEmpty())
            timeline = SessionTimeline::fromBase(base);
        std::vector<Event> events;
        m_store.readEvents(
            id, [&events](Event &&event) { events.push_back(std::move(event)); }, cut);
        for (const Event &event : inOrder(std::move(events)))
            timeline.apply(event, m_settings.rules);
        m_store.setBase(id, timeline.toBase());
        m_store.deleteEvents(id, cut);
    }
    m_store.deleteNotices(cut);
    // Also when nothing was that old: from here on an event from before the cut is refused, so the
    // log has to say so.
    if (!ids.isEmpty())
        m_store.setLogStart(cut);
    transaction.commit();
    for (auto &[id, member] : m_members)
        std::erase_if(member.notices, [cut](const auto &entry) { return entry.time < cut; });
    if (ids.isEmpty())
        return false;
    m_logStart = cut;
    for (auto &[id, member] : m_members)
        member.timeline.trim(cut);
    return ids.size() == kPruneSessions;
}

} // namespace highraven
