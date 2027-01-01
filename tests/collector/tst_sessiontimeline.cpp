#include "Events.h"
#include "collector/SessionTimeline.h"

#include <QJsonDocument>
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
QString told(const SessionTimeline &timeline, bool hasDetails = false)
{
    QStringList parts;
    for (const auto &entry : timeline.entries()) {
        if (!hasDetails && isDetail(entry.kind))
            continue;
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
    void waitsWithoutGettingStuck();
    void subagentsKeepItInTheBackground();
    void listsTheSubagents();
    void subagentsThatAreManyOrUnseen();
    void theCacheIsThatOfTheLastTurn();
    void aLostSubagentIsForgotten();
    void aNewProcessHasNoSubagents();
    void anEndBeforeItsStartLeavesNoneOpen();
    void endsAWaitOnCiAtItsLimit();
    void endsAWaitOnCiForAReason();
    void offersToBeArchived();
    void otherWorkKeepsItInTheBackground();
    void aQuestionCanWaitForASubagent();
    void aQuestionCanWaitForCi();
    void aQuestionWaitsOnlySoLong();
    void otherWorkGoesQuiet();
    void otherWorkWithASubagentCanBeStuck();
    void theAgentCountsItsSubagents();
    void keepsWhyATurnEnded();
    void tellsOfOneCompactionOnce();
    void tellsWhatItAsked();
    void tellsWhyATurnFailed();
    void tellsWhichStepsItFinished();
    void tellsOfEachLinkOnce();
    void marksMyPrompts();
    void startsUnknown();
    void aSummaryAloneIsAPlaceholder();
    void keepsTheLastProgress();
    void reportsGoOnAfterAPause();
    void aReportLeavesTheQuestionOpen();
    void knowsMyLastPrompt_data();
    void knowsMyLastPrompt();
    void asidesLeaveTheClocksAlone();
    void keepsTheRightTitle();
    void keepsTheNewestOfEverythingElse();
    void keepsOnlySoMuch();
    void aCompactionMayLeaveTheTasksOutOfDate();
    void knowsWhenAListOfTasksBegan();
    void leavesRestsOutOfThePace();
    void remembersTheStepsOfListsThatAreOver();
    void collectsPullRequests();
    void asksOnlyForWhatIsOpen();
    void remembersWhichEventSetTheState();
    void guessesThatASilentToolWaits();
    void guessesOnlyWhereNothingIsAnnounced();
    void theEventSaysWhenToWorry();
    void anyLaterEventDisarmsIt();
    void eachSubagentIsSilentByItself();
    void aSubagentAtWorkExplainsTheSilence();
    void aGuessWaitsUntilTheQuestionIsOver();
    void anAnnouncedWaitTakesThePlaceOfAGuess();
    void aGuessIsNoLongerStuck();
    void dropsWhatATurnSaysAgain();
    void aTurnCanEndTwice();
    void dropsWhatAnOldTurnSays();
    void asksAgainInTheSameTurn();
    void endsOnce();
    void endsWithItsProcess();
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
             "state working<needs_input; state finished<working; summary finished; end ended"_s);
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

void SessionTimelineTest::waitsWithoutGettingStuck()
{
    Script s(u"s1"_s);
    QVERIFY(!after({s.turn(kNoon), s.ask(kNoon + 1min, {})}, kNoon + 24h).session().stuck);
    QVERIFY(!after({s.turn(kNoon), s.turnEnd(kNoon + 1min)}, kNoon + 24h).session().stuck);
    QVERIFY(!after({s.turn(kNoon), s.turnEnd(kNoon + 1min, kPull)}, kNoon + 1h).session().stuck);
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
    QVERIFY(!silent.advance(kNoon + 48min - 1ms, {}));
    QVERIFY(silent.advance(kNoon + 48min, {}));
    QVERIFY(silent.session().stuck);
    timeline.apply(s.subagent(EventType::SubagentEnd, kNoon + 4min, u"a2"_s), {});
    QCOMPARE(timeline.session().state, State::Finished);
    QCOMPARE(timeline.session().subagents, 0);
}

// With what they were started for, and those that ended for some minutes more.
void SessionTimelineTest::listsTheSubagents()
{
    Script s(u"s1"_s);
    const auto details = [&s](Time time, const QString &id, const QString &task,
                              const QString &parent = {}) {
        Event event = s.event(EventType::Details, time);
        event.subagentId = id;
        event.subagentTask = task;
        event.subagentParent = parent;
        return event;
    };
    // The details of one come before its start, as the two overlap.
    SessionTimeline timeline =
        after({s.turn(kNoon), s.subagent(EventType::SubagentStart, kNoon + 1min, u"a1"_s),
               details(kNoon + 1min, u"a1"_s, u"Look around"_s),
               details(kNoon + 2min, u"a2"_s, u"Count"_s, u"a1"_s),
               s.subagent(EventType::SubagentStart, kNoon + 2min + 1s, u"a2"_s)});
    QCOMPARE(timeline.session().lastEventAt, kNoon + 2min + 1s);
    QCOMPARE(timeline.session().state, State::Working);
    QList<SubagentRun> runs = timeline.session().subagentRuns;
    QCOMPARE(runs.size(), 2);
    QCOMPARE(runs[0], (SubagentRun{.id = u"a1"_s,
                                   .type = u"Explore"_s,
                                   .task = u"Look around"_s,
                                   .parentId = {},
                                   .effort = {},
                                   .startedAt = kNoon + 1min,
                                   .endedAt = {}}));
    QCOMPARE(runs[1].task, u"Count"_s);
    QCOMPARE(runs[1].parentId, u"a1"_s);

    // The effort comes with what it does.
    Event tool = s.tool(kNoon + 3min, u"a2"_s);
    tool.subagentEffort = u"high"_s;
    timeline.apply(tool, {});
    QCOMPARE(timeline.session().subagentRuns[1].effort, u"high"_s);
    timeline.apply(s.subagent(EventType::SubagentEnd, kNoon + 4min, u"a2"_s), {});
    QCOMPARE(timeline.session().subagents, 1);
    timeline = SessionTimeline::fromBase(timeline.toBase());
    timeline.apply(details(kNoon + 5min, u"a3"_s, u"Not started"_s), {});
    runs = timeline.session().subagentRuns;
    QCOMPARE(runs.size(), 2);
    QCOMPARE(runs[1].endedAt, kNoon + 4min);
    QCOMPARE(runs[1].effort, u"high"_s);

    // It gets more work, and nobody says again what it is for.
    timeline.apply(s.subagent(EventType::SubagentStart, kNoon + 6min, u"a2"_s), {});
    runs = timeline.session().subagentRuns;
    QCOMPARE(runs.size(), 2);
    QCOMPARE(runs[1].task, u"Count"_s);
    QCOMPARE(runs[1].startedAt, kNoon + 6min);
    QVERIFY(!isSet(runs[1].endedAt));

    timeline.apply(s.subagent(EventType::SubagentEnd, kNoon + 7min, u"a2"_s), {});
    timeline.apply(s.tool(kNoon + 7min + kEndedSubagentStays, {}), {});
    QCOMPARE(timeline.session().subagentRuns.size(), 2);
    timeline.apply(s.tool(kNoon + 8min + kEndedSubagentStays, {}), {});
    QCOMPARE(timeline.session().subagentRuns.size(), 1);
    timeline.apply(s.end(kNoon + 20min), {});
    QVERIFY(timeline.session().subagentRuns.isEmpty());
}

void SessionTimelineTest::subagentsThatAreManyOrUnseen()
{
    Script s(u"s1"_s);
    // One whose start was not seen is not said to have begun when it was first heard of.
    Event end = s.turnEnd(kNoon + 1min);
    end.runningSubagents = 2;
    SessionTimeline timeline = after({s.turn(kNoon), end});
    QVERIFY(timeline.session().subagentRuns.isEmpty());
    timeline.apply(s.tool(kNoon + 2min, u"x1"_s), {});
    QCOMPARE(timeline.session().subagents, 2);
    QCOMPARE(timeline.session().subagentRuns.size(), 1);
    QVERIFY(!isSet(timeline.session().subagentRuns[0].startedAt));

    // Those that run take the place of those that ended.
    QList<Event> events{s.turn(kNoon)};
    for (int i = 0; i < 40; ++i)
        events << s.subagent(EventType::SubagentStart, kNoon + std::chrono::seconds(i + 1),
                             u"a%1"_s.arg(i));
    for (int i = 0; i < 20; ++i)
        events << s.subagent(EventType::SubagentEnd, kNoon + 1min + std::chrono::seconds(i),
                             u"a%1"_s.arg(i));
    timeline = after(events);
    QCOMPARE(timeline.session().subagents, 20);
    const QList<SubagentRun> runs = timeline.session().subagentRuns;
    QCOMPARE(runs.size(), kMaxSubagentRuns);
    QCOMPARE(runs.first().id, u"a10"_s); // the newest ten of those that ended
    QCOMPARE(std::ranges::count_if(runs, [](const auto &run) { return !isSet(run.endedAt); }), 20);

    // Of those that ended only the newest are kept, however many come at once.
    events = {s.turn(kNoon)};
    for (int i = 0; i < 300; ++i) {
        events << s.subagent(EventType::SubagentStart, kNoon + 1min, u"b%1"_s.arg(i))
               << s.subagent(EventType::SubagentEnd, kNoon + 1min, u"b%1"_s.arg(i));
    }
    timeline = after(events);
    QCOMPARE(timeline.toBase()["subagents"_L1].toArray().size(), 100);
    QCOMPARE(timeline.session().subagentRuns.size(), kMaxSubagentRuns);
    QCOMPARE(std::ranges::count(timeline.session().subagentRuns, u"b299"_s, &SubagentRun::id), 1);
}

void SessionTimelineTest::theCacheIsThatOfTheLastTurn()
{
    Script s(u"s1"_s);
    const auto cache = [&s](Time time) {
        Event event = s.event(EventType::Details, time);
        event.cache = ContextCache{.until = time + 1h, .tokens = 40000};
        return event;
    };
    SessionTimeline timeline =
        after({s.turn(kNoon), s.turnEnd(kNoon + 1min), cache(kNoon + 1min + 10ms)});
    QCOMPARE(timeline.session().state, State::Finished);
    QCOMPARE(timeline.session().lastEventAt, kNoon + 1min);
    QCOMPARE(timeline.session().cache->tokens, 40000);
    QCOMPARE(SessionTimeline::fromBase(timeline.toBase()).session().cache,
             timeline.session().cache);
    SessionTimeline compacted = timeline;
    compacted.apply(s.event(EventType::ContextCompact, kNoon + 2min), {});
    QVERIFY(!compacted.session().cache);
    timeline.apply(s.turn(kNoon + 2min), {});
    QVERIFY(!timeline.session().cache);
}

void SessionTimelineTest::aLostSubagentIsForgotten()
{
    Script s(u"s1"_s);
    const QList<Event> events{s.turn(kNoon),
                              s.subagent(EventType::SubagentStart, kNoon + 1min, u"a1"_s),
                              s.tool(kNoon + 30min, u"a1"_s)};
    QCOMPARE(after(events + QList{s.turnEnd(kNoon + 90min)}).session().state, State::Background);
    QCOMPARE(after(events + QList{s.turnEnd(kNoon + 91min)}).session().state, State::Finished);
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
    // A reminder of the same wait does not start its clock again.
    SessionTimeline timeline = after({s.turn(kNoon), s.turnEnd(kNoon + 1min, kPull),
                                      s.event(EventType::TurnIdle, kNoon + 2min)});
    QCOMPARE(timeline.session().state, State::Background);
    QCOMPARE(timeline.session().waitPr, kPull);
    QVERIFY(timeline.session().waitSince == kNoon + 1min);
    QVERIFY(!timeline.advance(kNoon + 2h + 1min - 1ms, {}));
    QVERIFY(timeline.advance(kNoon + 5h, {}));
    QCOMPARE(timeline.session().state, State::Finished);
    QVERIFY(timeline.session().stateSince == kNoon + 2h + 1min);
    QVERIFY(timeline.session().lastEventAt == kNoon + 2min);
    QCOMPARE(told(timeline),
             u"state working<unknown; state background<working; state finished<background (cap)"_s);
}

void SessionTimelineTest::endsAWaitOnCiForAReason()
{
    Script s(u"s1"_s);
    const QList<Event> events{s.turn(kNoon), s.turnEnd(kNoon + 1min, kPull)};
    Event merged = s.event(EventType::CiWaitEnd, kNoon + 5min);
    merged.waitPr = kPull;
    merged.reason = u"merged"_s;
    const SessionTimeline timeline = after(events + QList{merged});
    QCOMPARE(timeline.session().state, State::Finished);
    QCOMPARE(timeline.session().waitPr, QString());
    QVERIFY(timeline.session().lastEventAt == kNoon + 1min);
    QCOMPARE(timeline.entries().back().detail, u"merged"_s);
    // About another pull request than the one it waits for now.
    merged.waitPr = u"https://github.com/example/shop/pull/3"_s;
    QCOMPARE(after(events + QList{merged}).session().state, State::Background);
}

void SessionTimelineTest::offersToBeArchived()
{
    Script s(u"s1"_s);
    Event end = s.turnEnd(kNoon + 1min);
    end.offersArchive = true;
    QList<Event> events{s.turn(kNoon), end};
    const SessionTimeline before = after(events);
    QCOMPARE(before.session().state, State::Finished);
    QVERIFY(before.session().offersArchive);
    QVERIFY(!before.session().needs);
    QVERIFY(SessionTimeline::fromBase(before.toBase()).session().offersArchive);
    events << s.turn(kNoon + 2min);
    QVERIFY(!after(events).session().offersArchive);
}

void SessionTimelineTest::otherWorkKeepsItInTheBackground()
{
    Script s(u"s1"_s);
    QList<Event> events{s.turn(kNoon), s.turnEndAtWork(kNoon + 1min)};
    const SessionTimeline before = after(events);
    QCOMPARE(before.session().state, State::Background);
    QVERIFY(before.session().background);
    QVERIFY(before.entries().back().background);
    // The base keeps it, for when the events are deleted.
    QVERIFY(SessionTimeline::fromBase(before.toBase()).session().background);

    // It is over before the limit: the agent goes on from its own prompt, and ends again.
    events << s.turn(kNoon + 16min) << s.tool(kNoon + 17min) << s.turnEnd(kNoon + 18min);
    const SessionTimeline timeline = after(events, kNoon + 1h);
    QCOMPARE(timeline.session().state, State::Finished);
    QVERIFY(!timeline.session().background);
    QVERIFY(!timeline.session().stuck);
    QCOMPARE(told(timeline), u"state working<unknown; state background<working; "
                             "state working<background; state finished<working"_s);
    QCOMPARE(timeline.timesIn(kNoon, kNoon + 1h).worked, 18 * 60);
}

void SessionTimelineTest::aQuestionCanWaitForASubagent()
{
    Script s(u"s1"_s);
    const Event asks = s.questionMeanwhile(kNoon + 1min, u"Which one?"_s);
    QList<Event> events{s.turn(kNoon), s.subagent(EventType::SubagentStart, kNoon + 30s, u"a1"_s),
                        asks, s.tool(kNoon + 2min, u"a1"_s)};
    const SessionTimeline before = after(events);
    QCOMPARE(before.session().state, State::Background);
    QVERIFY(before.session().asksMeanwhile());
    QCOMPARE(before.session().needs->message, u"Which one?"_s);
    QVERIFY(SessionTimeline::fromBase(before.toBase()).session().asksMeanwhile());

    // Now nothing goes on without the answer. It is still the same question.
    events << s.subagent(EventType::SubagentEnd, kNoon + 3min, u"a1"_s);
    const SessionTimeline timeline = after(events);
    QCOMPARE(timeline.session().state, State::NeedsInput);
    QCOMPARE(timeline.session().needs->message, u"Which one?"_s);
    QVERIFY(timeline.session().stateSince == kNoon + 3min);
    QCOMPARE(timeline.session().stateEvent, asks.nativeEvent);
    QCOMPARE(timeline.stateEventId(), asks.id);
    QCOMPARE(told(timeline), u"state working<unknown; state background<working; "
                             "state needs_input<background"_s);

    // My answer ends it.
    events << s.turn(kNoon + 4min);
    QVERIFY(!after(events).session().needs);
}

void SessionTimelineTest::aQuestionCanWaitForCi()
{
    Script s(u"s1"_s);
    Event asks = s.questionMeanwhile(kNoon + 1min, u"Which one?"_s);
    asks.waitPr = kPull;
    Event merged = s.event(EventType::CiWaitEnd, kNoon + 5min);
    merged.waitPr = kPull;
    merged.reason = u"merged"_s;
    const QList<Event> events{s.turn(kNoon), asks};
    QVERIFY(after(events).session().asksMeanwhile());
    const SessionTimeline timeline = after(events + QList{merged});
    QCOMPARE(timeline.session().state, State::NeedsInput);
    QCOMPARE(timeline.session().needs->message, u"Which one?"_s);
    QVERIFY(timeline.session().stateSince == kNoon + 5min);
    QCOMPARE(timeline.entries().back().detail, u"merged"_s);
}

// Such as beside a server that was left running, which never ends.
void SessionTimelineTest::aQuestionWaitsOnlySoLong()
{
    Script s(u"s1"_s);
    Event asks = s.questionMeanwhile(kNoon, u"Which one?"_s);
    asks.background = true;
    SessionTimeline timeline = after({s.turn(kNoon - 1min), asks});
    const Rules rules;
    QVERIFY(rules.stuck < rules.backgroundStuck); // the shorter one counts
    QVERIFY(!timeline.advance(kNoon + rules.stuck - 1ms, rules));
    QVERIFY(timeline.session().asksMeanwhile());
    QVERIFY(timeline.advance(kNoon + rules.stuck, rules));
    QCOMPARE(timeline.session().state, State::NeedsInput);
    QVERIFY(!timeline.session().stuck);
    QVERIFY(timeline.session().stateSince == kNoon + rules.stuck);
    QCOMPARE(timeline.session().needs->message, u"Which one?"_s);

    const QList<Event> events{s.turn(kNoon - 1min), asks};
    Rules other;
    other.stuck = 0ms;
    QVERIFY(after(events, kNoon + other.backgroundStuck - 1ms, other).session().asksMeanwhile());
    QCOMPARE(after(events, kNoon + other.backgroundStuck, other).session().state,
             State::NeedsInput);
    other = {};
    other.backgroundStuck = 0ms;
    QVERIFY(after(events, kNoon + 5h, other).session().asksMeanwhile());
}

// M20: a server left running never ends, and a longer wait wakes the session by itself, so after
// 45 minutes without a word it is idle, not possibly stuck.
void SessionTimelineTest::otherWorkGoesQuiet()
{
    Script s(u"s1"_s);
    const QList<Event> events{s.turn(kNoon), s.turnEndAtWork(kNoon + 1min)};
    const Rules rules;
    SessionTimeline timeline = after(events);
    QVERIFY(!timeline.advance(kNoon + 1min + rules.backgroundStuck - 1ms, rules));
    QCOMPARE(timeline.session().state, State::Background);
    QVERIFY(timeline.advance(kNoon + 1min + rules.backgroundStuck, rules));
    QCOMPARE(timeline.session().state, State::Finished);
    QVERIFY(!timeline.session().stuck);
    QVERIFY(!timeline.session().background);
    QVERIFY(timeline.session().stateSince == kNoon + 46min);
    QCOMPARE(told(timeline), u"state working<unknown; state background<working; "
                             "state finished<background (quiet)"_s);
    QVERIFY(!after(events, kNoon + 47min).session().stuck);
    // The time in the background counts, up to the limit.
    QCOMPARE(timeline.timesIn(kNoon, kNoon + 1h).worked, 46 * 60);
    // The base keeps it.
    QCOMPARE(SessionTimeline::fromBase(timeline.toBase()).session().state, State::Finished);
    // A limit of none keeps it at work.
    Rules never;
    never.backgroundStuck = 0ms;
    QCOMPARE(after(events, kNoon + 5h, never).session().state, State::Background);
}

// Beside a subagent, silence is still possibly stuck.
void SessionTimelineTest::otherWorkWithASubagentCanBeStuck()
{
    Script s(u"s1"_s);
    Event end = s.turnEndAtWork(kNoon + 1min);
    const QList<Event> events{s.turn(kNoon),
                              s.subagent(EventType::SubagentStart, kNoon + 30s, u"a1"_s), end};
    QVERIFY(!after(events, kNoon + 45min).session().stuck);
    const SessionTimeline timeline = after(events, kNoon + 47min);
    QVERIFY(timeline.session().stuck);
    QCOMPARE(timeline.session().state, State::Background);
}

// The turn's end says how many run: the collector's list follows it.
void SessionTimelineTest::theAgentCountsItsSubagents()
{
    Script s(u"s1"_s);
    const auto endSaying = [&](Time time, int running) {
        Event event = s.turnEnd(time);
        event.runningSubagents = running;
        return event;
    };
    // More than it knows: their starts were not seen.
    QList<Event> events{s.turn(kNoon), endSaying(kNoon + 1min, 2)};
    SessionTimeline timeline = after(events);
    QCOMPARE(timeline.session().state, State::Background);
    QCOMPARE(timeline.session().subagents, 2);
    QVERIFY(isAtWork(timeline.session()));
    QCOMPARE(SessionTimeline::fromBase(timeline.toBase()).session().subagents, 2);
    // The end of one it does not know takes one of them away; an event of another adopts it.
    timeline.apply(s.subagent(EventType::SubagentEnd, kNoon + 2min, u"x1"_s), {});
    QCOMPARE(timeline.session().subagents, 1);
    timeline.apply(s.tool(kNoon + 3min, u"x2"_s), {});
    QCOMPARE(timeline.session().subagents, 1);
    timeline.apply(s.subagent(EventType::SubagentEnd, kNoon + 4min, u"x2"_s), {});
    QCOMPARE(timeline.session().subagents, 0);
    QCOMPARE(timeline.session().state, State::Finished);

    // Fewer than it knows: those silent longest were lost.
    events = {s.turn(kNoon),
              s.subagent(EventType::SubagentStart, kNoon + 10s, u"a1"_s),
              s.subagent(EventType::SubagentStart, kNoon + 20s, u"a2"_s),
              s.subagent(EventType::SubagentStart, kNoon + 30s, u"a3"_s),
              s.tool(kNoon + 50s, u"a1"_s),
              endSaying(kNoon + 1min, 1)};
    timeline = after(events);
    QCOMPARE(timeline.session().subagents, 1);
    timeline.apply(s.subagent(EventType::SubagentEnd, kNoon + 2min, u"a1"_s), {});
    QCOMPARE(timeline.session().subagents, 0);
    QCOMPARE(timeline.session().state, State::Finished);

    // None: the list is empty.
    QCOMPARE(after({s.turn(kNoon), s.subagent(EventType::SubagentStart, kNoon + 10s, u"a1"_s),
                    endSaying(kNoon + 1min, 0)})
                 .session()
                 .state,
             State::Finished);
    // A turn's end that says nothing leaves the list alone.
    QCOMPARE(after({s.turn(kNoon), s.subagent(EventType::SubagentStart, kNoon + 10s, u"a1"_s),
                    s.turnEnd(kNoon + 1min)})
                 .session()
                 .subagents,
             1);

    // The next turn, the session's end, or a new process end the unseen ones.
    events = {s.turn(kNoon), endSaying(kNoon + 1min, 2)};
    QCOMPARE(after(events + QList{s.turn(kNoon + 2min)}).session().subagents, 0);
    QCOMPARE(after(events + QList{s.end(kNoon + 2min)}).session().subagents, 0);
    QCOMPARE(after(events + QList{s.start(kNoon + 2min, u"resume"_s)}).session().subagents, 0);
}

void SessionTimelineTest::keepsWhyATurnEnded()
{
    Script s(u"s1"_s);
    const auto reason = [](const QList<Event> &events) {
        return after(events).session().stopReason;
    };
    Event stopped = s.turnEnd(kNoon + 1min);
    stopped.stopReason = u"cancelled"_s;
    const QList<Event> events{s.turn(kNoon), stopped};
    QCOMPARE(reason(events), u"cancelled"_s);
    QCOMPARE(reason(events + QList{s.event(EventType::TurnIdle, kNoon + 2min)}), u"cancelled"_s);
    QCOMPARE(reason(events + QList{s.turn(kNoon + 2min)}), QString());
    QCOMPARE(reason({s.turn(kNoon), s.turnEnd(kNoon + 1min)}), QString());

    const Session session = after(events).session();
    QCOMPARE(Session::fromJson(session.toJson()).stopReason, u"cancelled"_s);
}

// Claude Code says it before the compaction, and again as the session goes on.
void SessionTimelineTest::tellsOfOneCompactionOnce()
{
    Script s(u"s1"_s);
    Event subagents = s.event(EventType::ContextCompact, kNoon + 17min);
    subagents.subagentId = u"a1"_s;
    const SessionTimeline timeline = after(
        {s.turn(kNoon), s.event(EventType::ContextCompact, kNoon + 1min),
         s.start(kNoon + 2min, u"compact"_s), s.event(EventType::ContextCompact, kNoon + 5min),
         s.start(kNoon + 16min, u"compact"_s), subagents});
    QCOMPARE(told(timeline, true),
             u"state working<unknown; compact working; compact working; compact working"_s);
    QCOMPARE(timeline.session().state, State::Working);
}

void SessionTimelineTest::tellsWhatItAsked()
{
    Script s(u"s1"_s);
    Event tool = s.ask(kNoon + 3min, {});
    tool.needs->tool = u"Bash"_s;
    const SessionTimeline timeline =
        after({s.turn(kNoon), s.ask(kNoon + 1min, u"Which one?"_s),
               s.ask(kNoon + 1min + 10s, u"Which one?"_s), s.ask(kNoon + 2min, u"And here?"_s),
               s.tool(kNoon + 2min + 30s), tool});
    QCOMPARE(told(timeline, true),
             u"state working<unknown; state needs_input<working; need needs_input; "
             "need needs_input; state working<needs_input; state needs_input<working; "
             "need needs_input"_s);
    QCOMPARE(timeline.entries().at(2).question, u"Which one?"_s);
    QCOMPARE(timeline.entries().at(2).reason, u"approval"_s);
    QCOMPARE(timeline.entries().at(3).question, u"And here?"_s);
    QCOMPARE(timeline.entries().back().tool, u"Bash"_s);

    // A guess names the tool that is silent.
    const SessionTimeline guessed = after({s.turn(kNoon), s.call(kNoon + 1min)}, kNoon + 10min);
    QCOMPARE(guessed.entries().back().kind, ActivityKind::Need);
    QVERIFY(guessed.entries().back().isInferred);
    QCOMPARE(guessed.entries().back().tool, u"run"_s);
}

void SessionTimelineTest::tellsWhyATurnFailed()
{
    Script s(u"s1"_s);
    Event failed = s.event(EventType::TurnError, kNoon + 1min);
    failed.failure = Failure{.reason = u"limit"_s, .limit = u"week"_s, .until = kNoon + 1h};
    const SessionTimeline timeline = after({s.turn(kNoon), failed});
    QCOMPARE(told(timeline, true), u"state working<unknown; state error<working; need error"_s);
    QCOMPARE(timeline.entries().back().failure, failed.failure);
    QCOMPARE(timeline.session().failure, failed.failure);
    QCOMPARE(Session::fromJson(timeline.session().toJson()).failure, failed.failure);
    QCOMPARE(SessionTimeline::fromBase(timeline.toBase()).session().failure, failed.failure);
    // It stays only as long as the error does.
    QVERIFY(!after({s.turn(kNoon), failed, s.turn(kNoon + 2h)}).session().failure);
    // Without a reason there is nothing to tell.
    QCOMPARE(told(after({s.turn(kNoon), s.event(EventType::TurnError, kNoon + 1min)}), true),
             u"state working<unknown; state error<working"_s);
}

void SessionTimelineTest::tellsWhichStepsItFinished()
{
    using Status = Task::Status;
    Script s(u"s1"_s);
    const auto listed = [&s](Time time, const QList<Task> &tasks) {
        Event event = s.tool(time);
        event.tasks = tasks;
        return event;
    };
    const SessionTimeline timeline = after(
        {s.turn(kNoon), listed(kNoon + 1min, {{u"Read"_s, Status::InProgress}, {u"Write"_s, {}}}),
         listed(kNoon + 2min, {{u"Read"_s, Status::Completed}, {u"Write"_s, {}}}),
         s.tool(kNoon + 3min),
         listed(kNoon + 4min, {{u"Read"_s, Status::Completed},
                               {u"Write"_s, Status::Completed},
                               {u"Test"_s, Status::Completed},
                               {u"Merge"_s, Status::Failed}}),
         listed(kNoon + 5min, {})});
    QCOMPARE(told(timeline, true), u"state working<unknown; steps working; steps working"_s);
    QCOMPARE(timeline.entries().at(1).steps, QStringList{u"Read"_s});
    QCOMPARE(timeline.entries().at(2).steps, (QStringList{u"Write"_s, u"Test"_s}));
}

void SessionTimelineTest::tellsOfEachLinkOnce()
{
    Script s(u"s1"_s);
    Event tool = s.tool(kNoon + 1min);
    tool.prUrls = {kPull};
    tool.tags = {{u"github.com/example/shop"_s, u"v1.7.0"_s}};
    Event again = tool;
    again.id = u"again"_s;
    again.time = kNoon + 2min;
    Event byHand = s.event(EventType::PullRequestLink, kNoon + 3min);
    byHand.prUrls = {kPull, u"https://github.com/example/shop/pull/5"_s, u"not a link"_s};
    const SessionTimeline timeline = after({s.turn(kNoon), tool, again, byHand});
    QCOMPARE(told(timeline, true),
             u"state working<unknown; pull working; tag working; pull working"_s);
    QCOMPARE(timeline.entries().at(1).pull, kPull);
    QCOMPARE(timeline.entries().at(2).repo, u"github.com/example/shop"_s);
    QCOMPARE(timeline.entries().at(2).tag, u"v1.7.0"_s);
    QCOMPARE(timeline.entries().at(3).pull, u"https://github.com/example/shop/pull/5"_s);
}

void SessionTimelineTest::marksMyPrompts()
{
    Script s(u"s1"_s);
    Event own = s.turn(kNoon + 3min);
    own.isOwnPrompt = true;
    const SessionTimeline timeline =
        after({s.turn(kNoon), s.question(kNoon + 1min, u"Merge?"_s), s.turn(kNoon + 2min),
               s.turnEnd(kNoon + 2min + 30s), own, s.ask(kNoon + 4min, u"Run it?"_s),
               s.tool(kNoon + 5min)});
    QList<bool> prompts;
    for (const auto &entry : timeline.entries()) {
        if (entry.kind == ActivityKind::State)
            prompts.append(entry.isMyPrompt);
    }
    QCOMPARE(prompts, (QList<bool>{true, false, true, false, false, false, false}));
}

void SessionTimelineTest::startsUnknown()
{
    Script s(u"s1"_s);
    const SessionTimeline timeline = after({s.event(EventType::ContextCompact, kNoon)});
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

void SessionTimelineTest::keepsTheLastProgress()
{
    Script s(u"s1"_s);
    Event forSummary = s.turn(kNoon + 8min);
    forSummary.forReport = true;
    SessionTimeline timeline =
        after({s.turn(kNoon), s.turnEnd(kNoon + 1min), s.progress(kNoon + 2min, 40),
               s.progress(kNoon + 7min, 55), forSummary, s.turnEnd(kNoon + 9min)},
              kNoon + 10min);
    QCOMPARE(timeline.session().state, State::Finished); // a report says nothing of it
    QVERIFY(timeline.session().progress);
    QCOMPARE(timeline.session().progress->percent.value_or(-1), 55);
    QVERIFY(timeline.session().progressAt == kNoon + 7min);
    // A turn that is only for another report does not make this one old.
    QVERIFY(timeline.session().lastPromptAt == kNoon);
    QVERIFY(!timeline.session().wasAskedSinceReport());
    for (const SessionTimeline::Entry &entry : timeline.entries())
        QVERIFY(entry.kind == ActivityKind::State || entry.kind == ActivityKind::Start);
    // Nor is it lost when the log forgets its events.
    timeline = SessionTimeline::fromBase(timeline.toBase());
    QCOMPARE(timeline.session().progress->percent.value_or(-1), 55);
    timeline.apply(s.turn(kNoon + 11min), {});
    QVERIFY(timeline.session().wasAskedSinceReport());
}

// The last report before a pause names no interval, so the end of the pause does.
void SessionTimelineTest::reportsGoOnAfterAPause()
{
    Script s(u"s1"_s);
    const auto resumed = [&s](Time at, bool areSummaries) {
        Event event = s.tool(at);
        event.resumes = {{.areSummaries = areSummaries, .everySeconds = 600}};
        return event;
    };
    SessionTimeline timeline =
        after({s.turn(kNoon), s.progress(kNoon + 1min, 40), s.turnEnd(kNoon + 1min),
               s.turn(kNoon + 1h), resumed(kNoon + 1h, false), resumed(kNoon + 1h, true)},
              kNoon + 1h + 1min);
    const Time now = kNoon + 1h + 1min;
    QCOMPARE(timeline.session().progressSchedule(now),
             (ReportSchedule{.due = kNoon + 1h + 10min, .ends = std::nullopt}));
    QVERIFY(timeline.session().progressAt == kNoon + 1min); // it is still that report
    QCOMPARE(timeline.session().summaryEverySeconds, 0);    // there is none
    timeline = SessionTimeline::fromBase(timeline.toBase());
    QVERIFY(timeline.session().progressSchedule(now).has_value());

    timeline.apply(s.summary(kNoon + 1h + 2min, u"Adding a cart"_s), {});
    timeline.apply(resumed(kNoon + 2h, true), {});
    QCOMPARE(timeline.session().summarySchedule(kNoon + 2h),
             (ReportSchedule{.due = kNoon + 2h + 10min, .ends = std::nullopt}));

    timeline.apply(s.progress(kNoon + 3h, 50), {}); // the next pause
    QVERIFY(!timeline.session().progressSchedule(kNoon + 3h));
    QVERIFY(!isSet(timeline.session().progressResumedAt));
}

// Its reply is only the report, so the question is still open as it was.
void SessionTimelineTest::aReportLeavesTheQuestionOpen()
{
    Script s(u"s1"_s);
    Event asks = s.question(kNoon + 1min, u"Which one?"_s);
    asks.needs->options = {u"The first"_s, u"The second"_s};
    asks.origin = EventOrigin::Text;
    asks.confidence = Confidence::Inferred;
    const auto inTurn = [](Event event) {
        event.turnId = u"t2"_s;
        return event;
    };
    const Event report = inTurn(s.reportTurn(kNoon + 5min));
    const Event end = inTurn(s.turnEnd(kNoon + 6min));
    Event again = inTurn(s.turnEnd(kNoon + 7min)); // which can come twice
    const auto isOpen = [&](const SessionTimeline &timeline) {
        const Session &session = timeline.session();
        return session.state == State::NeedsInput && session.needs == asks.needs &&
               session.stateSince == kNoon + 1min && session.mayNeedInput() && !session.stillAsks;
    };
    QVERIFY(isOpen(after({s.turn(kNoon), asks, report, end})));
    QVERIFY(isOpen(after({s.turn(kNoon), asks, report, end, again})));
    // Not one that I answered, nor one that the report went wrong after.
    QCOMPARE(after({s.turn(kNoon), asks, s.turn(kNoon + 2min), s.turnEnd(kNoon + 3min), report,
                    end})
                 .session()
                 .state,
             State::Finished);
    Event fails = end;
    fails.stopReason = u"error"_s;
    QCOMPARE(after({s.turn(kNoon), asks, report, fails}).session().state, State::Error);
    // An approval has events of its own.
    QCOMPARE(
        after({s.turn(kNoon), s.ask(kNoon + 1min, u"May I?"_s), report, end}).session().state,
        State::Finished);
}

// M25: 'm' is a prompt of mine, 'o' one of the agent's own, 'r' one for a report and 's' one of a
// subagent, a minute apart.
void SessionTimelineTest::knowsMyLastPrompt_data()
{
    QTest::addColumn<QString>("prompts");
    QTest::addColumn<int>("mine"); // which one is the last of mine, or -1
    QTest::addColumn<int>("last"); // the last that is not for a report, or -1
    QTest::newRow("mine, own, report") << u"mor"_s << 0 << 1;
    QTest::newRow("mine, report, own") << u"mro"_s << 0 << 2;
    QTest::newRow("own, mine, report") << u"omr"_s << 1 << 1;
    QTest::newRow("own, report, mine") << u"orm"_s << 2 << 2;
    QTest::newRow("report, mine, own") << u"rmo"_s << 1 << 2;
    QTest::newRow("report, own, mine") << u"rom"_s << 2 << 2;
    QTest::newRow("mine twice") << u"mm"_s << 1 << 1;
    QTest::newRow("own alone") << u"o"_s << -1 << 0;
    QTest::newRow("report alone") << u"r"_s << -1 << -1;
    QTest::newRow("mine, a subagent's") << u"ms"_s << 0 << 1;
}

void SessionTimelineTest::knowsMyLastPrompt()
{
    QFETCH(QString, prompts);
    QFETCH(int, mine);
    QFETCH(int, last);
    Script s(u"s1"_s);
    QList<Event> events{s.start(kNoon - 1min)};
    for (qsizetype i = 0; i < prompts.size(); ++i) {
        Event turn = s.turn(kNoon + i * 1min);
        turn.isOwnPrompt = prompts.at(i) == u'o';
        turn.forReport = prompts.at(i) == u'r';
        if (prompts.at(i) == u's')
            turn.subagentId = u"a1"_s;
        events.append(turn);
    }
    const auto at = [](int prompt) { return prompt < 0 ? kNoTime : kNoon + prompt * 1min; };
    const SessionTimeline whole = after(events);
    QCOMPARE(whole.session().myPromptAt, at(mine));
    QCOMPARE(whole.session().lastPromptAt, at(last));
    // Nor is it lost when the log forgets its events, wherever it is cut.
    for (qsizetype cut = 1; cut <= events.size(); ++cut) {
        SessionTimeline timeline = SessionTimeline::fromBase(after(events.first(cut)).toBase());
        for (const Event &event : events.sliced(cut))
            timeline.apply(event, {});
        QCOMPARE(timeline.session().myPromptAt, at(mine));
        QCOMPARE(timeline.session().lastPromptAt, at(last));
    }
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
    // Nor does one say that a silent tool goes on.
    QCOMPARE(after({s.call(kNoon), s.summary(kNoon + 10s, u"Adding a cart"_s)}, kNoon + 1min)
                 .session()
                 .state,
             State::NeedsInput);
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
    first.tasks = QList<Task>{{u"Test"_s, Task::Status::InProgress, kNoon}};
    first.unreadable = QStringList{u"tokens"_s};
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
    QCOMPARE(timeline.session().tasks, *first.tasks);
    QCOMPARE(timeline.session().unreadable, *first.unreadable);
    QCOMPARE(SessionTimeline::fromBase(timeline.toBase()).session().tasks, *first.tasks);
    Event none = s.tool(kNoon + 2min);
    none.repos = QList<Repo>();
    none.open.emplace();
    none.tasks.emplace();
    none.unreadable.emplace();
    timeline.apply(none, {});
    QVERIFY(timeline.session().repos.isEmpty());
    QVERIFY(timeline.session().open.isEmpty());
    QVERIFY(timeline.session().tasks.isEmpty());
    QVERIFY(timeline.session().unreadable.isEmpty());
}

// Of what each event can add to, from a machine that sends what no session has.
void SessionTimelineTest::keepsOnlySoMuch()
{
    Script s(u"s1"_s);
    QList<Event> events{s.turn(kNoon)};
    for (int i = 0; i < 1500; ++i) {
        // Each a moment later, so that they stay in this order.
        Event event = s.subagent(EventType::SubagentStart, kNoon + std::chrono::milliseconds(i + 1),
                                 u"a%1"_s.arg(i));
        event.agentData = {{u"name%1"_s.arg(i), QString(100, u'x')}};
        events.append(event);
    }
    const Session session = after(events).session();
    QCOMPARE(session.subagents, 1000);
    QVERIFY(session.agentData.contains("name0"_L1));
    QVERIFY(!session.agentData.contains("name1499"_L1));
    QVERIFY(QJsonDocument(session.agentData).toJson(QJsonDocument::Compact).size() <= 16 * 1024);
    // They still end.
    events.append(s.subagent(EventType::SubagentEnd, kNoon + 2s, u"a0"_s));
    QCOMPARE(after(events).session().subagents, 999);
}

void SessionTimelineTest::aCompactionMayLeaveTheTasksOutOfDate()
{
    Script s(u"s1"_s);
    Event listed = s.tool(kNoon);
    listed.tasks = QList<Task>{{u"Build"_s, Task::Status::InProgress, kNoon},
                               {u"Test"_s, Task::Status::Pending, {}}};
    QList<Event> events{s.turn(kNoon - 1min), listed};
    SessionTimeline timeline = after(events);
    QCOMPARE(timeline.session().tasksAt, kNoon);
    QVERIFY(!isSet(timeline.session().compactedAt));
    QVERIFY(!timeline.session().tasksMayBeOutOfDate());

    // A subagent keeps no list, so its compaction says nothing of it.
    Event ofSubagent = s.event(EventType::ContextCompact, kNoon + 1min);
    ofSubagent.subagentId = u"a1"_s;
    events << ofSubagent;
    QVERIFY(!isSet(after(events).session().compactedAt));

    events << s.event(EventType::ContextCompact, kNoon + 2min)
           << s.start(kNoon + 3min, QString::fromLatin1(kSourceCompact)) << s.tool(kNoon + 4min);
    timeline = after(events);
    QCOMPARE(timeline.session().compactedAt, kNoon + 3min);
    QCOMPARE(timeline.session().tasksAt, kNoon); // nothing changed it since
    QVERIFY(timeline.session().tasksMayBeOutOfDate());
    // It is kept with what the log forgets, as with a collector that starts again.
    const Session kept = SessionTimeline::fromBase(timeline.toBase()).session();
    QCOMPARE(kept.tasksAt, kNoon);
    QCOMPARE(kept.compactedAt, kNoon + 3min);
    QVERIFY(kept.tasksMayBeOutOfDate());
    // A new prompt does not change that, nor does the end.
    events << s.turn(kNoon + 5min);
    QVERIFY(after(events).session().tasksMayBeOutOfDate());

    // The same list again says that the agent still has it, but not that it changed.
    Event same = s.tool(kNoon + 5min + 30s);
    same.tasks = listed.tasks;
    events << same;
    timeline = after(events);
    QCOMPARE(timeline.session().tasksAt, kNoon);
    QCOMPARE(timeline.session().tasksSince, kNoon);
    QCOMPARE(timeline.session().tasksConfirmedAt, same.time);
    QVERIFY(!timeline.session().tasksMayBeOutOfDate());
    QCOMPARE(SessionTimeline::fromBase(timeline.toBase()).session().tasksConfirmedAt, same.time);

    // The agent goes on with its list.
    Event next = s.tool(kNoon + 6min);
    next.tasks = QList<Task>{{u"Build"_s, Task::Status::Completed, {}},
                             {u"Test"_s, Task::Status::InProgress, kNoon + 6min}};
    const qsizetype nextAt = events.size();
    events << next;
    timeline = after(events);
    QCOMPARE(timeline.session().tasksAt, kNoon + 6min);
    QVERIFY(!isSet(timeline.session().tasksConfirmedAt));
    QVERIFY(!timeline.session().tasksMayBeOutOfDate());

    // A compaction after it marks it again, and stays for a session that ended.
    events << s.event(EventType::ContextCompact, kNoon + 7min) << s.end(kNoon + 8min);
    timeline = after(events);
    QCOMPARE(timeline.session().state, State::Ended);
    QVERIFY(timeline.session().tasksMayBeOutOfDate());

    // A list that is over says nothing that goes on.
    Event over = s.tool(kNoon + 6min);
    over.tasks = QList<Task>{{u"Build"_s, Task::Status::Completed, {}},
                             {u"Test"_s, Task::Status::Failed, {}}};
    events[nextAt] = over;
    QVERIFY(!after(events).session().tasksMayBeOutOfDate());
    // Nor is there anything to confirm.
    Event again = s.tool(kNoon + 6min + 30s);
    again.tasks = over.tasks;
    events.insert(nextAt + 1, again);
    QCOMPARE(after(events).session().tasksAt, kNoon + 6min);
    QVERIFY(!isSet(after(events).session().tasksConfirmedAt));
}

void SessionTimelineTest::knowsWhenAListOfTasksBegan()
{
    Script s(u"s1"_s);
    const auto listing = [&](Time time, QList<Task> tasks) {
        Event event = s.tool(time);
        event.tasks = std::move(tasks);
        return event;
    };
    QList<Event> events{s.turn(kNoon - 1min),
                        listing(kNoon, {{u"Build"_s, Task::Status::InProgress, kNoon},
                                        {u"Test"_s, Task::Status::Pending, {}}})};
    QCOMPARE(after(events).session().tasksSince, kNoon);
    // Going on with it keeps when it began.
    events << listing(kNoon + 10min, {{u"Build"_s, Task::Status::Completed, {}},
                                      {u"Test"_s, Task::Status::InProgress, kNoon + 10min}});
    SessionTimeline timeline = after(events);
    QCOMPARE(timeline.session().tasksSince, kNoon);
    QCOMPARE(timeline.session().leftAtPace(kNoon + 12min), std::chrono::milliseconds(8min));
    QCOMPARE(SessionTimeline::fromBase(timeline.toBase()).session().tasksSince, kNoon);
    // Once it is over, the next list begins anew.
    events << listing(kNoon + 20min, {{u"Build"_s, Task::Status::Completed, {}},
                                      {u"Test"_s, Task::Status::Completed, {}}})
           << listing(kNoon + 30min, {{u"Ship"_s, Task::Status::InProgress, kNoon + 30min}});
    QCOMPARE(after(events).session().tasksSince, kNoon + 30min);
    // No list, no beginning.
    events << listing(kNoon + 40min, {});
    QVERIFY(!isSet(after(events).session().tasksSince));
}

void SessionTimelineTest::remembersTheStepsOfListsThatAreOver()
{
    using Status = Task::Status;
    Script s(u"s1"_s);
    const auto listing = [&](Time time, const QList<Status> &steps) {
        Event event = s.tool(time);
        event.tasks.emplace();
        for (const Status step : steps)
            event.tasks->append({u"Step %1"_s.arg(event.tasks->size()), step, {}});
        return event;
    };
    const Status done = Status::Completed;
    const Status now = Status::InProgress;
    const Status next = Status::Pending;
    // The first step takes 4 minutes, and the second one 6, with an hour of rest in it.
    QList<Event> events{s.turn(kNoon), listing(kNoon, {now, next}),
                        listing(kNoon + 4min, {done, now})};
    QVERIFY(after(events).pastSteps().empty()); // it goes on
    events << s.turnEnd(kNoon + 5min) << s.turn(kNoon + 65min);
    // Another word for the same step begins none, and a step more is one left.
    events << listing(kNoon + 66min, {done, now, next})
           << listing(kNoon + 70min, {done, done, done});
    SessionTimeline timeline = after(events);
    QCOMPARE(timeline.pastSteps().size(), size_t(2));
    const PastStep &first = timeline.pastSteps().at(0);
    QCOMPARE(first.listEndedAt, kNoon + 70min);
    QCOMPARE(first.left, 2);
    QCOMPARE(first.before, 0);
    QCOMPARE(first.lasted, 4 * 60);
    QCOMPARE(first.toEnd, 10 * 60);
    const PastStep &second = timeline.pastSteps().at(1);
    QCOMPARE(second.left, 1);
    QCOMPARE(second.before, 4 * 60);
    QCOMPARE(second.lasted, 6 * 60);
    QCOMPARE(second.toEnd, 6 * 60);

    // The same list again is no other one.
    events << listing(kNoon + 71min, {done, done, done});
    QCOMPARE(after(events).pastSteps().size(), size_t(2));
    // Those that the log forgot are gone.
    timeline.trim(kNoon + 70min);
    QCOMPARE(timeline.pastSteps().size(), size_t(2));
    timeline.trim(kNoon + 71min);
    QVERIFY(timeline.pastSteps().empty());
    // Half a list says nothing of a whole one.
    timeline = after({s.turn(kNoon), listing(kNoon, {now, next})});
    timeline.trim(kNoon + 1min);
    timeline.apply(listing(kNoon + 5min, {done, done}), {});
    QVERIFY(timeline.pastSteps().empty());
}

void SessionTimelineTest::leavesRestsOutOfThePace()
{
    Script s(u"s1"_s);
    const auto listing = [&](Time time, QList<Task> tasks) {
        Event event = s.tool(time);
        event.tasks = std::move(tasks);
        return event;
    };
    const Task build{u"Build"_s, Task::Status::InProgress, kNoon};
    const Task built{u"Build"_s, Task::Status::Completed, {}};
    const Task ship{u"Ship"_s, Task::Status::Pending, {}};
    const Time second = kNoon + 10h + 10min;
    const Task test{u"Test"_s, Task::Status::InProgress, second};

    // It worked for 4 minutes, rested for 10 hours, and worked for 6 more. What it rested before
    // the list began does not count.
    QList<Event> events{
        s.turn(kNoon - 3h),
        s.turnEnd(kNoon - 2h),
        s.turn(kNoon - 1min),
        listing(kNoon, {build, {u"Test"_s, Task::Status::Pending, {}}, ship}),
        s.turnEnd(kNoon + 4min),
    };
    QCOMPARE(after(events).tasksRest(), (TasksRest{.done = 0, .since = kNoon + 4min}));
    events << s.turn(kNoon + 10h + 4min);
    QCOMPARE(after(events).tasksRest(), (TasksRest{.step = 10 * 3600}));
    events << listing(second, {built, test, ship});
    QCOMPARE(after(events).tasksRest(), (TasksRest{.done = 10 * 3600}));
    const auto left = [&events](Time now) {
        const SessionTimeline timeline = after(events);
        Session session = timeline.session();
        session.tasksRest = timeline.tasksRest();
        return session.leftAtPace(now);
    };
    QCOMPARE(left(second + 2min), std::chrono::milliseconds(18min));

    // A question in the second step: what is left stands still until I answer.
    events << s.ask(second + 3min, u"Which one?"_s);
    QCOMPARE(after(events).tasksRest(), (TasksRest{.done = 10 * 3600, .since = second + 3min}));
    QCOMPARE(left(second + 5h), std::chrono::milliseconds(17min));
    events << s.tool(second + 63min);
    QCOMPARE(after(events).tasksRest(), (TasksRest{.done = 10 * 3600, .step = 3600}));
    QCOMPARE(left(second + 65min), std::chrono::milliseconds(15min));

    // Work in the background is no rest.
    QList<Event> atWork = events;
    atWork << s.turnEndAtWork(second + 66min);
    QCOMPARE(after(atWork).tasksRest(), (TasksRest{.done = 10 * 3600, .step = 3600}));

    // One that is over is not of the next list, and none is without a list.
    events << listing(second + 70min, {built,
                                       {u"Test"_s, Task::Status::Completed, {}},
                                       {u"Ship"_s, Task::Status::Completed, {}}})
           << listing(second + 80min, {{u"Rest"_s, Task::Status::InProgress, second + 80min}});
    QCOMPARE(after(events).tasksRest(), TasksRest());
    events << listing(second + 90min, {}) << s.turnEnd(second + 91min);
    QCOMPARE(after(events).tasksRest(), TasksRest());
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

void SessionTimelineTest::guessesThatASilentToolWaits()
{
    Script s(u"s1"_s);
    const Event call = s.call(kNoon + 1min);
    SessionTimeline timeline = after({s.turn(kNoon), call}, kNoon + 80s - 1ms);
    QCOMPARE(timeline.session().state, State::Working);
    QVERIFY(timeline.nextGuess() == kNoon + 80s);
    QVERIFY(timeline.advance(kNoon + 80s, {}));
    const Session &session = timeline.session();
    QCOMPARE(session.state, State::NeedsInput);
    QVERIFY(session.mayNeedInput());
    QCOMPARE(session.stateOrigin, EventOrigin::Timer);
    QCOMPARE(session.stateEvent, u"Native:tool.start"_s);
    QVERIFY(session.stateEventAt == kNoon + 1min);
    QVERIFY(session.stateSince == kNoon + 80s);
    QCOMPARE(session.needs->reason, u"approval"_s);
    QCOMPARE(session.needs->tool, u"run"_s);
    QCOMPARE(timeline.stateEventId(), call.id);
    QVERIFY(timeline.entries().back().isInferred);
    // Once, however long it lasts.
    QVERIFY(!isSet(timeline.nextGuess()));
    QVERIFY(!timeline.advance(kNoon + 30 * 24h, {}));
    timeline.apply(s.tool(kNoon + 30 * 24h), {});
    QCOMPARE(timeline.session().state, State::Working);
    QVERIFY(!isSet(timeline.session().stateEventAt));
    QCOMPARE(timeline.session().stateOrigin, EventOrigin::NotSaid);
    QCOMPARE(told(timeline), u"state working<unknown; state needs_input<working; "
                             "state working<needs_input"_s);
}

void SessionTimelineTest::guessesOnlyWhereNothingIsAnnounced()
{
    Script s(u"s1"_s);
    Event call = s.call(kNoon);
    Rules off;
    off.silentTool = 0ms;
    QCOMPARE(after({call}, kNoon + 10min, off).session().state, State::Working);
    call.worryAfter = 5s; // also then
    QCOMPARE(after({call}, kNoon + 10min, off).session().state, State::Working);
    for (const auto approval : {Capabilities::Wait::Announced, Capabilities::Wait::None}) {
        call.capabilities->approval = approval;
        QCOMPARE(after({call}, kNoon + 10min).session().state, State::Working);
    }
    call.capabilities.reset();
    QCOMPARE(after({call}, kNoon + 10min).session().state, State::Working);
    // The newest one counts.
    QCOMPARE(
        after({s.call(kNoon - 1min), s.tool(kNoon - 1min), call}, kNoon + 10min).session().state,
        State::NeedsInput);
}

void SessionTimelineTest::theEventSaysWhenToWorry()
{
    Script s(u"s1"_s);
    Event call = s.call(kNoon);
    call.worryAfter = 5s;
    QVERIFY(after({call}, kNoon + 1h).session().stateSince == kNoon + 5s);
    call.worryAfter = 90s;
    QCOMPARE(after({call}, kNoon + 89s).session().state, State::Working);
    QVERIFY(after({call}, kNoon + 1h).session().stateSince == kNoon + 90s);
}

void SessionTimelineTest::anyLaterEventDisarmsIt()
{
    Script s(u"s1"_s);
    const Event call = s.call(kNoon);
    for (const EventType type :
         {EventType::TurnStart, EventType::ToolEnd, EventType::TurnEnd, EventType::TurnIdle,
          EventType::TurnError, EventType::ContextCompact, EventType::SubagentStart,
          EventType::SessionStart, EventType::SessionEnd}) {
        Event next = s.event(type, kNoon + 10s);
        next.subagentId = type == EventType::SubagentStart ? u"a1"_s : QString();
        const State state = after({call, next}, kNoon + 10min).session().state;
        QVERIFY2(state != State::NeedsInput, qPrintable(toText(type)));
        QCOMPARE(state, after({call, next}).session().state); // as the event left it
    }
    // The next tool has a time of its own.
    QVERIFY(after({call, s.call(kNoon + 10s)}, kNoon + 10min).session().stateSince == kNoon + 30s);
    // And when it was a guess already, the event says that it goes on.
    const SessionTimeline gone =
        after({call, s.event(EventType::ContextCompact, kNoon + 1min)}, kNoon + 10min);
    QCOMPARE(gone.session().state, State::Working);
}

void SessionTimelineTest::eachSubagentIsSilentByItself()
{
    Script s(u"s1"_s);
    QList<Event> events{s.turn(kNoon), s.subagent(EventType::SubagentStart, kNoon, u"a1"_s),
                        s.subagent(EventType::SubagentStart, kNoon, u"a2"_s),
                        s.call(kNoon + 1s, u"a1"_s)};
    // The other one works on, which says nothing about the first.
    for (int i = 2; i < 60; i += 2)
        events.append(s.tool(kNoon + std::chrono::seconds(i), u"a2"_s));
    SessionTimeline timeline = after(events, kNoon + 1min);
    QVERIFY(timeline.session().mayNeedInput());
    QCOMPARE(timeline.session().needs->subagentId, u"a1"_s);
    QVERIFY(timeline.session().stateSince == kNoon + 21s);
    QCOMPARE(told(timeline), u"state working<unknown; state needs_input<working"_s);
    timeline.apply(s.tool(kNoon + 2min, u"a1"_s), {});
    QCOMPARE(timeline.session().state, State::Working);
    // After the turn it is the background that waits, and goes on.
    const QList<Event> background{s.turn(kNoon),
                                  s.subagent(EventType::SubagentStart, kNoon, u"a1"_s),
                                  s.call(kNoon + 1s, u"a1"_s), s.turnEnd(kNoon + 5s)};
    QVERIFY(after(background, kNoon + 1min).session().mayNeedInput());
    QCOMPARE(after(background + QList{s.tool(kNoon + 1min, u"a1"_s)}).session().state,
             State::Background);
    QCOMPARE(after(background + QList{s.subagent(EventType::SubagentEnd, kNoon + 1min, u"a1"_s)})
                 .session()
                 .state,
             State::Finished);
}

// The tool that starts a subagent is silent for as long as that works.
void SessionTimelineTest::aSubagentAtWorkExplainsTheSilence()
{
    Script s(u"s1"_s);
    const QList<Event> events{s.call(kNoon),
                              s.subagent(EventType::SubagentStart, kNoon + 1s, u"a1"_s),
                              s.tool(kNoon + 3min, u"a1"_s)};
    QCOMPARE(after(events, kNoon + 4min).entries().size(), std::size_t(1));
    // Also when starting it had to be approved first.
    const QList<Event> late{s.call(kNoon),
                            s.subagent(EventType::SubagentStart, kNoon + 1min, u"a1"_s)};
    QCOMPARE(after(late, kNoon + 2min).session().state, State::Working);
}

void SessionTimelineTest::aGuessWaitsUntilTheQuestionIsOver()
{
    Script s(u"s1"_s);
    QList<Event> events{s.turn(kNoon), s.call(kNoon + 1s, u"a1"_s),
                        s.ask(kNoon + 2s, u"Which one?"_s, u"a2"_s)};
    const SessionTimeline asking = after(events, kNoon + 1min);
    QVERIFY(!asking.session().mayNeedInput());
    QCOMPARE(asking.session().needs->message, u"Which one?"_s);
    QVERIFY(!isSet(asking.nextGuess()));
    const SessionTimeline answered =
        after(events + QList{s.tool(kNoon + 2min, u"a2"_s)}, kNoon + 2min);
    QVERIFY(answered.session().mayNeedInput());
    QVERIFY(answered.session().stateSince == kNoon + 2min);
}

void SessionTimelineTest::anAnnouncedWaitTakesThePlaceOfAGuess()
{
    Script s(u"s1"_s);
    const Event asks = s.ask(kNoon + 1min, {});
    const SessionTimeline timeline = after({s.call(kNoon), asks});
    QCOMPARE(timeline.session().state, State::NeedsInput);
    QVERIFY(!timeline.session().mayNeedInput());
    QCOMPARE(timeline.stateEventId(), asks.id);
    QVERIFY(timeline.session().stateSince == kNoon + 1min);
    QVERIFY(!timeline.entries().back().isInferred);
}

void SessionTimelineTest::aGuessIsNoLongerStuck()
{
    Script s(u"s1"_s);
    Event call = s.call(kNoon);
    call.worryAfter = 30min;
    SessionTimeline timeline = after({call}, kNoon + 25min);
    QVERIFY(timeline.session().stuck);
    timeline.advance(kNoon + 2h, {});
    QVERIFY(!timeline.session().stuck);
    QVERIFY(timeline.session().mayNeedInput());
}

namespace
{

Event ofTurn(Event event, const QString &turn)
{
    event.turnId = turn;
    return event;
}

} // namespace

void SessionTimelineTest::dropsWhatATurnSaysAgain()
{
    Script s(u"s1"_s);
    const QList<Event> events{ofTurn(s.turn(kNoon), u"t1"_s),
                              ofTurn(s.turnEnd(kNoon + 1min), u"t1"_s)};
    const Event again = ofTurn(s.turnEnd(kNoon + 2h), u"t1"_s);
    QVERIFY(after(events).isRepeat(again));
    const SessionTimeline timeline = after(events + QList{again});
    QVERIFY(timeline.session().lastEventAt == kNoon + 1min); // not even a sign of life
    QCOMPARE(timeline.entries().size(), std::size_t(2));
    // Something else of it is no repeat.
    const Event asks = ofTurn(s.question(kNoon + 2h, u"Which one?"_s), u"t1"_s);
    QCOMPARE(after(events + QList{asks}).session().state, State::NeedsInput);
    QVERIFY(!after(events).isRepeat(ofTurn(s.turn(kNoon + 2h), u"t1"_s)));
    // Nor is anything that does not say of which turn it is.
    QVERIFY(after({s.turn(kNoon), s.turnEnd(kNoon + 1min), s.turnEnd(kNoon + 2min)})
                .session()
                .lastEventAt == kNoon + 2min);
}

// Work in the background wakes the agent, and the same turn ends again.
void SessionTimelineTest::aTurnCanEndTwice()
{
    Script s(u"s1"_s);
    QList<Event> events{ofTurn(s.turn(kNoon), u"t1"_s),
                        s.subagent(EventType::SubagentStart, kNoon + 1s, u"a1"_s),
                        ofTurn(s.turnEnd(kNoon + 1min), u"t1"_s),
                        s.subagent(EventType::SubagentEnd, kNoon + 5min, u"a1"_s),
                        ofTurn(s.tool(kNoon + 6min), u"t1"_s)};
    QCOMPARE(after(events).session().state, State::Working);
    events << ofTurn(s.turnEnd(kNoon + 7min), u"t1"_s);
    QCOMPARE(after(events).session().state, State::Finished);
    QVERIFY(after(events).session().lastEventAt == kNoon + 7min);
}

void SessionTimelineTest::dropsWhatAnOldTurnSays()
{
    Script s(u"s1"_s);
    const QList<Event> events{
        ofTurn(s.turn(kNoon), u"t1"_s), ofTurn(s.ask(kNoon + 1min, {}), u"t1"_s),
        ofTurn(s.turnEnd(kNoon + 2min), u"t1"_s), ofTurn(s.turn(kNoon + 3min), u"t2"_s)};
    for (const Event &old : {s.turnEnd(kNoon + 4min), s.ask(kNoon + 4min, {}),
                             s.question(kNoon + 4min, u"Which one?"_s)})
        QCOMPARE(after(events + QList{ofTurn(old, u"t1"_s)}).session().state, State::Working);
    // A subagent of the old turn can still ask.
    QCOMPARE(
        after(events + QList{ofTurn(s.ask(kNoon + 4min, {}, u"a1"_s), u"t1"_s)}).session().state,
        State::NeedsInput);
    // The old turn goes on after all, and then its end counts.
    QCOMPARE(after(events + QList{ofTurn(s.tool(kNoon + 4min), u"t1"_s),
                                  ofTurn(s.turnEnd(kNoon + 5min), u"t1"_s)})
                 .session()
                 .state,
             State::Finished);
    // The end of a turn that never ended is no repeat.
    QCOMPARE(after({ofTurn(s.turn(kNoon), u"t1"_s), ofTurn(s.turn(kNoon + 1min), u"t2"_s),
                    ofTurn(s.turnEnd(kNoon + 2min), u"t1"_s)})
                 .session()
                 .state,
             State::Finished);
}

void SessionTimelineTest::asksAgainInTheSameTurn()
{
    Script s(u"s1"_s);
    const Event second = ofTurn(s.ask(kNoon + 3min, {}), u"t1"_s);
    const SessionTimeline timeline =
        after({ofTurn(s.turn(kNoon), u"t1"_s), ofTurn(s.ask(kNoon + 1min, {}), u"t1"_s),
               ofTurn(s.tool(kNoon + 2min), u"t1"_s), second});
    QCOMPARE(timeline.session().state, State::NeedsInput);
    QCOMPARE(timeline.stateEventId(), second.id);
}

void SessionTimelineTest::endsOnce()
{
    Script s(u"s1"_s);
    QCOMPARE(told(after({s.start(kNoon), s.end(kNoon + 1min), s.end(kNoon + 2min)})),
             u"start idle (startup); end ended"_s);
}

// Watcher found its process gone, some time after the last sign of it.
void SessionTimelineTest::endsWithItsProcess()
{
    Script s(u"s1"_s);
    Event end = s.end(kNoon + 2h);
    end.reason = u"process_exit"_s;
    end.origin = EventOrigin::Liveness;
    end.nativeEvent.clear();
    end.lastSeenAt = kNoon + 5min;
    const Event late = s.tool(kNoon + 4min);
    const QList<Event> events{s.start(kNoon, u"startup"_s), s.turn(kNoon + 1min), late, end};
    const SessionTimeline timeline = after(events);
    QCOMPARE(told(timeline), u"start idle (startup); state working<idle; stuck working; "
                             "end ended (process_exit)"_s);
    QCOMPARE(timeline.session().state, State::Ended);
    QCOMPARE(timeline.session().stateOrigin, EventOrigin::Liveness);
    QVERIFY(timeline.session().stateEventAt == kNoon + 5min);

    // The user resumes it, and it has nothing of that left.
    const Session again = after(events + QList{s.turn(kNoon + 3h)}).session();
    QCOMPARE(again.state, State::Working);
    QVERIFY(!isSet(again.stateEventAt));
    QCOMPARE(again.stateOrigin, EventOrigin::NotSaid);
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
               s.turn(kNoon + 25min), // idle 10: a finished turn asked nothing
               s.tool(kNoon + 75min), // worked 20, then stuck for 30
               s.subagent(EventType::SubagentStart, kNoon + 76min, u"a1"_s),
               s.turnEnd(kNoon + 80min, kPull),                            // worked 5
               s.subagent(EventType::SubagentEnd, kNoon + 85min, u"a1"_s), // worked 5
               s.turn(kNoon + 100min),                                     // CI only: idle 15
               s.end(kNoon + 101min)});                                    // worked 1
    const WorkTimes all = timeline.timesIn(kNoTime, kNoon + 24h);
    QCOMPARE(all.worked, (10 + 20 + 5 + 5 + 1) * 60);
    QCOMPARE(all.background, 5 * 60); // the subagent after the turn
    QCOMPARE(all.waiting, 0);
    QCOMPARE(all.idle, (5 + 10 + 30 + 15) * 60);
    // Parts add up to the whole.
    WorkTimes sum;
    for (Time from = kNoon; from < kNoon + 3h; from += 7min) {
        const WorkTimes part = timeline.timesIn(from, from + 7min);
        sum.worked += part.worked;
        sum.waiting += part.waiting;
        sum.idle += part.idle;
        sum.background += part.background;
    }
    QVERIFY(sum == all);
    HoursCount count;
    QCOMPARE(timeline.countedIn(kNoTime, kNoon + 24h, count), all.worked);
    count.background = false;
    QCOMPARE(timeline.countedIn(kNoTime, kNoon + 24h, count), all.worked - all.background);

    // A wait for my answer counts up to its longest, also when it goes on past an hour.
    const SessionTimeline asks =
        after({s.turn(kNoon + 2h), s.tool(kNoon + 2h + 15min), s.tool(kNoon + 2h + 30min),
               s.tool(kNoon + 2h + 45min), s.question(kNoon + 2h + 50min, u"Which one?"_s)},
              kNoon + 6h);
    count.waiting = true;
    count.longestWait = 30min;
    QCOMPARE(asks.countedIn(kNoon + 2h, kNoon + 3h, count), 60 * 60);
    QCOMPARE(asks.countedIn(kNoon + 3h, kNoon + 4h, count), 20 * 60);
    QCOMPARE(asks.countedIn(kNoon + 4h, kNoon + 5h, count), 0);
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
    QCOMPARE(ready->state, State::Finished);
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
                              ofTurn(s.turn(kNoon + 11min), u"t1"_s),
                              s.call(kNoon + 12min),
                              s.call(kNoon + 12min + 10s, u"a2"_s),
                              s.tool(kNoon + 14min),
                              s.tool(kNoon + 15min, u"a2"_s),
                              ofTurn(s.turnEnd(kNoon + 16min), u"t1"_s),
                              ofTurn(s.turnEnd(kNoon + 17min), u"t1"_s),
                              ofTurn(s.turn(kNoon + 18min), u"t2"_s),
                              ofTurn(s.turnEnd(kNoon + 19min), u"t1"_s),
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
    QCOMPARE(told(timeline), u"state finished<working"_s);
    QVERIFY(timeline.firstKnown() == kNoon + 15min);
    QVERIFY(timeline.timesIn(kNoTime, kNoon + 30min) == (WorkTimes{5 * 60, 0, 10 * 60}));
}

QTEST_GUILESS_MAIN(SessionTimelineTest)
#include "tst_sessiontimeline.moc"
