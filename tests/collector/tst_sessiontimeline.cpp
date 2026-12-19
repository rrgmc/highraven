#include "Events.h"
#include "collector/SessionTimeline.h"

#include <QTest>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

using State = SessionState;

namespace
{

SessionTimeline after(QList<Event> events, Time until = kNoTime, const Rules &rules = {})
{
    std::sort(events.begin(), events.end(), happenedBefore);
    SessionTimeline timeline;
    for (const Event &event : std::as_const(events))
        timeline.apply(event, rules);
    if (isSet(until))
        timeline.advance(until, rules);
    return timeline;
}

// "start idle; state working<idle; stuck working; end ended"
QString told(const SessionTimeline &timeline)
{
    QStringList parts;
    for (const auto &entry : timeline.entries()) {
        QString part = toText(entry.kind) + u' ' + toText(entry.state);
        if (entry.from)
            part += u'<' + toText(*entry.from);
        if (!entry.detail.isEmpty())
            part += u" ("_s + entry.detail + u')';
        parts.append(part);
    }
    return parts.join(u"; "_s);
}

const QString kPull = u"https://github.com/example/shop/pull/4"_s;

} // namespace

class SessionTimelineTest : public QObject
{
    Q_OBJECT

private slots:
    void tellsADay();
    void goesStuckAndMovesAgain();
    void waitsForMeWithoutGettingStuck();
    void subagentsKeepItInTheBackground();
    void aLostSubagentIsForgotten();
    void aNewProcessHasNoSubagents();
    void anEndBeforeItsStartLeavesNoneOpen();
    void endsAWaitOnCiAtItsLimit();
    void endsAWaitOnCiForAReason();
    void aWaitOnCiIsNeverStuck();
    void keepsTheClockOfTheSameWait();
    void compactionChangesNothing();
    void startsUnknown();
    void aSummaryAloneIsAPlaceholder();
    void asidesLeaveTheClocksAlone();
    void keepsTheRightTitle();
    void keepsTheNewestOfEverythingElse();
    void collectsPullRequests();
    void asksOnlyForWhatIsOpen();
    void remembersWhichEventSetTheState();
    void endsOnce();
    void showsOnlyPlainReasons();
    void countsTime();
    void knowsItsPast();
    void goesOnFromItsBase();
    void trims();
};

void SessionTimelineTest::tellsADay()
{
    Script s(u"s1"_s);
    const SessionTimeline timeline =
        after({s.start(kNoon), s.turn(kNoon + 1min), s.tool(kNoon + 2min), s.ask(kNoon + 3min, {}),
               s.tool(kNoon + 4min), s.turnEnd(kNoon + 5min),
               s.summary(kNoon + 6min, u"Adding a cart"_s), s.end(kNoon + 7min)});
    QCOMPARE(told(timeline),
             u"start idle (startup); state working<idle; state needs_input<working; "
             "state working<needs_input; state ready<working; summary ready; end ended"_s);
    const Session &session = timeline.session();
    QCOMPARE(session.id, u"claude:s1"_s);
    QCOMPARE(session.state, State::Ended);
    QVERIFY(session.startedAt == kNoon);
    QVERIFY(session.stateSince == kNoon + 7min);
    QVERIFY(session.lastEventAt == kNoon + 7min);
    QVERIFY(session.lastPromptAt == kNoon + 1min);
    QCOMPARE(session.summary, u"Adding a cart"_s);
    QVERIFY(session.summaryAt == kNoon + 6min);
}

void SessionTimelineTest::goesStuckAndMovesAgain()
{
    Script s(u"s1"_s);
    const QList<Event> events{s.turn(kNoon), s.tool(kNoon + 1min)};
    QVERIFY(!after(events, kNoon + 21min - 1ms).session().stuck);
    SessionTimeline timeline = after(events, kNoon + 21min);
    QVERIFY(timeline.session().stuck);
    QCOMPARE(timeline.session().state, State::Working);
    QVERIFY(!timeline.advance(kNoon + 2h, {})); // once is enough
    // It moves again into the same state, and that shows.
    timeline.apply(s.tool(kNoon + 3h), {});
    QVERIFY(!timeline.session().stuck);
    QCOMPARE(told(timeline), u"state working<unknown; stuck working; state working<working"_s);
    QVERIFY(timeline.entries().at(1).time == kNoon + 21min);
    // Without anyone having looked in between, it is the same.
    Script again(u"s1"_s);
    QCOMPARE(told(after({again.turn(kNoon), again.tool(kNoon + 1min), again.tool(kNoon + 3h)})),
             told(timeline));
    Rules off;
    off.stuck = 0ms;
    QVERIFY(!after(events, kNoon + 24h, off).session().stuck);
}

void SessionTimelineTest::waitsForMeWithoutGettingStuck()
{
    Script s(u"s1"_s);
    QVERIFY(!after({s.turn(kNoon), s.ask(kNoon + 1min, {})}, kNoon + 24h).session().stuck);
    QVERIFY(!after({s.turn(kNoon), s.turnEnd(kNoon + 1min)}, kNoon + 24h).session().stuck);
}

void SessionTimelineTest::subagentsKeepItInTheBackground()
{
    Script s(u"s1"_s);
    const QList<Event> events{
        s.turn(kNoon), s.subagent(EventType::SubagentStart, kNoon + 1min, u"a1"_s),
        s.subagent(EventType::SubagentStart, kNoon + 1min, u"a2"_s), s.turnEnd(kNoon + 2min)};
    SessionTimeline timeline = after(events);
    QCOMPARE(timeline.session().state, State::Background);
    QCOMPARE(timeline.session().subagents, 2);
    QCOMPARE(timeline.entries().back().subagents, 2);
    timeline.apply(s.subagent(EventType::SubagentEnd, kNoon + 3min, u"a1"_s), {});
    QCOMPARE(timeline.session().state, State::Background);
    // One that is still running and silent is possibly stuck.
    SessionTimeline silent = timeline;
    QVERIFY(silent.advance(kNoon + 23min, {}));
    QVERIFY(silent.session().stuck);
    timeline.apply(s.subagent(EventType::SubagentEnd, kNoon + 4min, u"a2"_s), {});
    QCOMPARE(timeline.session().state, State::Ready);
    QCOMPARE(timeline.session().subagents, 0);
}

void SessionTimelineTest::aLostSubagentIsForgotten()
{
    Script s(u"s1"_s);
    const QList<Event> events{s.turn(kNoon),
                              s.subagent(EventType::SubagentStart, kNoon + 1min, u"a1"_s),
                              s.tool(kNoon + 30min, u"a1"_s)};
    QCOMPARE(after(events + QList{s.turnEnd(kNoon + 90min)}).session().state, State::Background);
    QCOMPARE(after(events + QList{s.turnEnd(kNoon + 91min)}).session().state, State::Ready);
}

void SessionTimelineTest::aNewProcessHasNoSubagents()
{
    Script s(u"s1"_s);
    const QList<Event> events{s.turn(kNoon),
                              s.subagent(EventType::SubagentStart, kNoon + 1min, u"a1"_s)};
    QCOMPARE(after(events + QList{s.start(kNoon + 2min, u"resume"_s)}).session().subagents, 0);
    QCOMPARE(after(events + QList{s.start(kNoon + 2min, u"clear"_s)}).session().subagents, 1);
    QCOMPARE(after(events + QList{s.end(kNoon + 2min)}).session().subagents, 0);
}

void SessionTimelineTest::anEndBeforeItsStartLeavesNoneOpen()
{
    Script s(u"s1"_s);
    // Both in the same millisecond, where the start comes first whatever their IDs say.
    const SessionTimeline timeline =
        after({s.turn(kNoon), s.subagent(EventType::SubagentEnd, kNoon + 1min, u"a1"_s),
               s.subagent(EventType::SubagentStart, kNoon + 1min, u"a1"_s)});
    QCOMPARE(timeline.session().subagents, 0);
}

void SessionTimelineTest::endsAWaitOnCiAtItsLimit()
{
    Script s(u"s1"_s);
    SessionTimeline timeline = after({s.turn(kNoon), s.turnEnd(kNoon + 1min, kPull)});
    QCOMPARE(timeline.session().state, State::Background);
    QCOMPARE(timeline.session().waitPr, kPull);
    QVERIFY(timeline.session().waitSince == kNoon + 1min);
    QVERIFY(!timeline.advance(kNoon + 2h + 1min - 1ms, {}));
    QVERIFY(timeline.advance(kNoon + 5h, {}));
    QCOMPARE(timeline.session().state, State::Ready);
    QVERIFY(timeline.session().stateSince == kNoon + 2h + 1min);
    QVERIFY(timeline.session().lastEventAt == kNoon + 1min);
    QCOMPARE(told(timeline),
             u"state working<unknown; state background<working; state ready<background (cap)"_s);
}

void SessionTimelineTest::endsAWaitOnCiForAReason()
{
    Script s(u"s1"_s);
    const QList<Event> events{s.turn(kNoon), s.turnEnd(kNoon + 1min, kPull)};
    Event merged = s.event(EventType::CiWaitEnd, kNoon + 5min);
    merged.waitPr = kPull;
    merged.reason = u"merged"_s;
    const SessionTimeline timeline = after(events + QList{merged});
    QCOMPARE(timeline.session().state, State::Ready);
    QCOMPARE(timeline.session().waitPr, QString());
    QVERIFY(timeline.session().lastEventAt == kNoon + 1min);
    QCOMPARE(timeline.entries().back().detail, u"merged"_s);
    // About another pull request than the one it waits for now.
    merged.waitPr = u"https://github.com/example/shop/pull/3"_s;
    QCOMPARE(after(events + QList{merged}).session().state, State::Background);
}

void SessionTimelineTest::aWaitOnCiIsNeverStuck()
{
    Script s(u"s1"_s);
    QVERIFY(!after({s.turn(kNoon), s.turnEnd(kNoon + 1min, kPull)}, kNoon + 1h).session().stuck);
}

void SessionTimelineTest::keepsTheClockOfTheSameWait()
{
    Script s(u"s1"_s);
    const SessionTimeline timeline = after({s.turn(kNoon), s.turnEnd(kNoon + 1min, kPull),
                                            s.event(EventType::TurnIdle, kNoon + 2min)});
    QVERIFY(timeline.session().waitSince == kNoon + 1min);
    QCOMPARE(timeline.session().state, State::Background);
}

void SessionTimelineTest::compactionChangesNothing()
{
    Script s(u"s1"_s);
    const SessionTimeline timeline =
        after({s.turn(kNoon), s.start(kNoon + 1min, u"compact"_s), s.tool(kNoon + 2min)});
    QCOMPARE(told(timeline), u"state working<unknown"_s);
    QCOMPARE(timeline.session().state, State::Working);
}

void SessionTimelineTest::startsUnknown()
{
    Script s(u"s1"_s);
    const SessionTimeline timeline = after({s.event(EventType::ToolStart, kNoon)});
    QCOMPARE(timeline.session().state, State::Unknown);
    QVERIFY(timeline.session().startedAt == kNoon);
}

void SessionTimelineTest::aSummaryAloneIsAPlaceholder()
{
    Script s(u"s1"_s);
    SessionTimeline timeline = after({s.summary(kNoon, u"Adding a cart"_s)}, kNoon + 48h);
    QVERIFY(!isSet(timeline.session().startedAt));
    QVERIFY(!isSet(timeline.session().lastEventAt));
    QCOMPARE(timeline.session().state, State::Unknown);
    QCOMPARE(timeline.session().project, u"example/shop"_s);
    QVERIFY(timeline.timesIn(kNoTime, kNoon + 48h).isEmpty());
    timeline.apply(s.turn(kNoon + 49h), {});
    QVERIFY(timeline.session().startedAt == kNoon + 49h);
    QCOMPARE(timeline.session().summary, u"Adding a cart"_s);
}

void SessionTimelineTest::asidesLeaveTheClocksAlone()
{
    Script s(u"s1"_s);
    Event summary = s.summary(kNoon + 10min, u"Adding a cart"_s);
    summary.title = u"Something else"_s;
    summary.titleSource = TitleSource::Custom;
    summary.project = u"example/other"_s;
    const SessionTimeline timeline = after({s.turn(kNoon), summary}, kNoon + 20min);
    QVERIFY(timeline.session().lastEventAt == kNoon);
    QVERIFY(timeline.session().stuck); // the summary is no sign of life
    QCOMPARE(timeline.session().title, QString());
    QCOMPARE(timeline.session().project, u"example/shop"_s);
}

void SessionTimelineTest::keepsTheRightTitle()
{
    Script s(u"s1"_s);
    const auto titled = [&s](Time time, const QString &title, TitleSource source) {
        Event event = s.turn(time);
        event.title = title;
        event.titleSource = source;
        return event;
    };
    QList<Event> events{titled(kNoon, u"first prompt"_s, TitleSource::Prompt),
                        titled(kNoon + 1min, u"second prompt"_s, TitleSource::Prompt)};
    QCOMPARE(after(events).session().title, u"first prompt"_s);
    events << titled(kNoon + 2min, u"Cart"_s, TitleSource::Custom)
           << titled(kNoon + 3min, u"third prompt"_s, TitleSource::Prompt);
    QCOMPARE(after(events).session().title, u"Cart"_s);
    events << titled(kNoon + 4min, u"The cart"_s, TitleSource::Custom);
    QCOMPARE(after(events).session().title, u"The cart"_s);
}

void SessionTimelineTest::keepsTheNewestOfEverythingElse()
{
    Script s(u"s1"_s);
    Event first = s.turn(kNoon);
    first.agentVersion = u"1.0"_s;
    first.cwd = u"/code/shop"_s;
    first.agentData = {{"a"_L1, 1}, {"b"_L1, 1}};
    first.repos = QList<Repo>{{u"."_s, u"github.com/example/shop"_s, u"main"_s, {}, kNoon}};
    const OpenLinks links{u"https://example.com/s1"_s, {}, {}};
    first.open = links;
    Event second = s.tool(kNoon + 1min);
    second.agentVersion = u"1.1"_s;
    second.project.clear();
    second.agentData = {{"b"_L1, 2}};
    SessionTimeline timeline = after({first, second});
    QCOMPARE(timeline.session().agentVersion, u"1.1"_s);
    QCOMPARE(timeline.session().project, u"example/shop"_s);
    QCOMPARE(timeline.session().cwd, u"/code/shop"_s);
    QCOMPARE(timeline.session().agentData, (QJsonObject{{"a"_L1, 1}, {"b"_L1, 2}}));
    QCOMPARE(timeline.session().repos.size(), 1); // the second one did not say
    QCOMPARE(timeline.session().open, links);
    Event none = s.tool(kNoon + 2min);
    none.repos = QList<Repo>();
    none.open.emplace();
    timeline.apply(none, {});
    QVERIFY(timeline.session().repos.isEmpty());
    QVERIFY(timeline.session().open.isEmpty());
}

void SessionTimelineTest::collectsPullRequests()
{
    Script s(u"s1"_s);
    QList<Event> events{s.turn(kNoon)};
    for (int i = 1; i <= 60; ++i) {
        Event tool = s.tool(kNoon + std::chrono::minutes(i));
        tool.prUrls = {u"https://github.com/example/shop/pull/%1"_s.arg(i)};
        events.append(tool);
    }
    Event again = s.event(EventType::PullRequestLink, kNoon + 2h);
    again.prUrls = {u"https://github.com/example/shop/pull/30"_s};
    events.append(again);
    const QList<PullLink> pulls = after(events).session().pulls;
    QCOMPARE(pulls.size(), 50);
    QCOMPARE(pulls.first().number, 30);
    QVERIFY(pulls.first().linkedAt == kNoon + 2h);
    QCOMPARE(pulls.at(1).number, 60);
    const auto thirties = std::count_if(pulls.begin(), pulls.end(),
                                        [](const PullLink &pull) { return pull.number == 30; });
    QCOMPARE(thirties, 1);
}

void SessionTimelineTest::asksOnlyForWhatIsOpen()
{
    Script s(u"s1"_s);
    const QList<Event> events{s.turn(kNoon), s.question(kNoon + 1min, u"Which one?"_s),
                              s.event(EventType::TurnIdle, kNoon + 2min), s.ask(kNoon + 3min, {})};
    const SessionTimeline timeline = after(events);
    QCOMPARE(timeline.session().state, State::NeedsInput);
    QVERIFY(timeline.session().needs);
    QCOMPARE(timeline.session().needs->message, u"Which one?"_s);
    QVERIFY(timeline.session().stateSince == kNoon + 1min);
    QVERIFY(!after(events + QList{s.turn(kNoon + 4min)}).session().needs);
}

void SessionTimelineTest::remembersWhichEventSetTheState()
{
    Script s(u"s1"_s);
    const Event wait = s.ask(kNoon + 1min, {});
    SessionTimeline timeline = after({s.turn(kNoon), wait});
    QCOMPARE(timeline.stateEventId(), wait.id);
    QCOMPARE(timeline.session().stateEvent, u"Native:input.required"_s);
    timeline.apply(s.ask(kNoon + 2min, {}), {}); // the same wait
    QCOMPARE(timeline.stateEventId(), wait.id);
}

void SessionTimelineTest::endsOnce()
{
    Script s(u"s1"_s);
    QCOMPARE(told(after({s.start(kNoon), s.end(kNoon + 1min), s.end(kNoon + 2min)})),
             u"start idle (startup); end ended"_s);
}

void SessionTimelineTest::showsOnlyPlainReasons()
{
    Script s(u"s1"_s);
    Event end = s.end(kNoon + 1min);
    end.reason = u"I typed: my secret"_s;
    QCOMPARE(told(after({s.start(kNoon, u"/home/me"_s), end})), u"start idle; end ended"_s);
}

void SessionTimelineTest::countsTime()
{
    Script s(u"s1"_s);
    const SessionTimeline timeline =
        after({s.start(kNoon), s.turn(kNoon + 5min), s.turnEnd(kNoon + 15min), // idle 5, worked 10
               s.turn(kNoon + 25min),                                          // waiting 10
               s.tool(kNoon + 75min), // worked 20, then stuck for 30
               s.subagent(EventType::SubagentStart, kNoon + 76min, u"a1"_s),
               s.turnEnd(kNoon + 80min, kPull),                            // worked 5
               s.subagent(EventType::SubagentEnd, kNoon + 85min, u"a1"_s), // worked 5
               s.turn(kNoon + 100min),                                     // CI only: idle 15
               s.end(kNoon + 101min)});                                    // worked 1
    const WorkTimes all = timeline.timesIn(kNoTime, kNoon + 24h);
    QCOMPARE(all.worked, (10 + 20 + 5 + 5 + 1) * 60);
    QCOMPARE(all.waiting, 10 * 60);
    QCOMPARE(all.idle, (5 + 30 + 15) * 60);
    // Parts add up to the whole.
    WorkTimes sum;
    for (Time from = kNoon; from < kNoon + 3h; from += 7min) {
        const WorkTimes part = timeline.timesIn(from, from + 7min);
        sum.worked += part.worked;
        sum.waiting += part.waiting;
        sum.idle += part.idle;
    }
    QVERIFY(sum == all);
}

void SessionTimelineTest::knowsItsPast()
{
    Script s(u"s1"_s);
    const SessionTimeline timeline = after({s.turn(kNoon), s.turnEnd(kNoon + 5min)}, kNoon + 1h);
    QVERIFY(!timeline.momentBefore(kNoon));
    const auto working = timeline.momentBefore(kNoon + 5min);
    QVERIFY(working);
    QCOMPARE(working->state, State::Working);
    QVERIFY(!working->isLatest);
    const auto ready = timeline.momentBefore(kNoon + 1h);
    QCOMPARE(ready->state, State::Ready);
    QVERIFY(ready->lastEvent == kNoon + 5min);
    QVERIFY(ready->isLatest);
}

// Wherever the log is cut, the rest goes on as if it were whole.
void SessionTimelineTest::goesOnFromItsBase()
{
    Script s(u"s1"_s);
    const QList<Event> events{s.start(kNoon),
                              s.turn(kNoon + 1min),
                              s.subagent(EventType::SubagentStart, kNoon + 2min, u"a1"_s),
                              s.turnEnd(kNoon + 3min),
                              s.question(kNoon + 4min, u"Which one?"_s),
                              s.event(EventType::TurnIdle, kNoon + 5min),
                              s.tool(kNoon + 6min, u"a1"_s),
                              s.turn(kNoon + 7min),
                              s.subagent(EventType::SubagentEnd, kNoon + 8min, u"a1"_s),
                              s.turnEnd(kNoon + 9min, kPull),
                              s.summary(kNoon + 10min, u"Adding a cart"_s),
                              s.end(kNoon + 5h)};
    const SessionTimeline whole = after(events);
    for (qsizetype cut = 1; cut < events.size(); ++cut) {
        SessionTimeline timeline = SessionTimeline::fromBase(after(events.first(cut)).toBase());
        for (const Event &event : events.sliced(cut)) {
            QVERIFY(timeline.isNext(event));
            timeline.apply(event, {});
        }
        QCOMPARE(timeline.toBase(), whole.toBase());
        // Its entries are the last ones of the whole, with the same numbers.
        QVERIFY(timeline.entries().size() <= whole.entries().size());
        auto expected = whole.entries().rbegin();
        for (auto it = timeline.entries().rbegin(); it != timeline.entries().rend(); ++it) {
            QCOMPARE(it->number, expected->number);
            QCOMPARE(it->state, expected->state);
            ++expected;
        }
        const Time from = events.at(cut).time;
        QVERIFY(timeline.timesIn(from, kNoon + 6h) == whole.timesIn(from, kNoon + 6h));
    }
}

void SessionTimelineTest::trims()
{
    Script s(u"s1"_s);
    SessionTimeline timeline =
        after({s.start(kNoon), s.turn(kNoon + 10min), s.turnEnd(kNoon + 20min)}, kNoon + 30min);
    timeline.trim(kNoon + 15min);
    QCOMPARE(told(timeline), u"state ready<working"_s);
    QVERIFY(timeline.firstKnown() == kNoon + 15min);
    QVERIFY(timeline.timesIn(kNoTime, kNoon + 30min) == (WorkTimes{5 * 60, 10 * 60, 0}));
}

QTEST_GUILESS_MAIN(SessionTimelineTest)
#include "tst_sessiontimeline.moc"
