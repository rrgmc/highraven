#include "TestBoard.h"

#include <QSignalSpy>
#include <QTest>

#include <functional>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

Event report(Script &script, Time time)
{
    Event made = script.turn(time);
    made.forReport = true;
    return made;
}

// The agent goes on by itself.
Event own(Script &script, Time time)
{
    Event made = script.turn(time);
    made.isOwnPrompt = true;
    return made;
}

Event brokenOff(Script &script, Time time)
{
    Event made = script.turnEnd(time);
    made.stopReason = u"cancelled"_s;
    return made;
}

Event failed(Script &script, Time time)
{
    return script.event(EventType::TurnError, time);
}

Event approval(Script &script, Time time, const QString &tool)
{
    Event made = script.ask(time, u"May I?"_s);
    made.needs->tool = tool;
    return made;
}

Event ran(Script &script, Time time, const QString &tool)
{
    Event made = script.tool(time);
    made.tool = tool;
    return made;
}

// I looked at the session in the agent's app at `time`, when it had come to `until`.
Event seen(Script &script, Time time, Time until)
{
    Event made = script.event(EventType::Seen, time);
    made.seenUntil = until;
    return made;
}

Time unseen(TestBoard &board, const Script &script)
{
    return board->session(script.key()).unseenSince;
}

void tickAt(TestBoard &board, Time time)
{
    board.setTime(time);
    board->tick();
}

// The session, but for what a look changes.
QJsonObject withoutTheMark(Session session)
{
    session.unseenSince = kNoTime;
    session.seenUntil = kNoTime;
    return session.toJson();
}

} // namespace

// What is new since I last looked (docs/collector.md, "Seen and unseen").
class SeenTest : public QObject
{
    Q_OBJECT

private slots:
    void whatIsNews_data();
    void whatIsNews();
    void whatMakesItSeen_data();
    void whatMakesItSeen();
    void howFarIHaveSeenIt();
    void aSingleNoticeSaysNothing();
    void aSecondQuestionIsNewAgain();
    void aQuestionThatCanWait();
    void aFinishIsNewsAtItsMoment();
    void aLookWithinThe15SecondsCounts();
    void newsAtTheMomentOfTheLook();
    void aLateEventBringsNothingOldBack();
    void aLateLookNeverGoesBack();
    void aClockThatIsAheadOrBehind();
    void aClockThatIsFarAhead();
    void aLookIsNoSignOfLife();
    void aLookAtASessionThatIsNotKnown();
    void aLookAndItsSessionInOneBatch();
    void staysAfterARestart();
    void outlivesTheLog();
    void theOldestStaysThroughManyTurns();
    void aDatabaseFromBefore();
    void mutedHidesItAndOnHoldDoesNot();
    void goesByTheTableOfLevels();
    void onHoldSetsTheQuestionAside();
    void archivedShowsNone();
    void aStaleOneStaysUnseen();
    void isNewsForAMinute_data();
    void isNewsForAMinute();
    void eachNewsHasItsOwnMinute();
    void oldNewsIsNoneAfterARestart();
    void changesNothingElse();
};

// The later of my last look and my last prompt: from then on the details say what happened.
void SeenTest::howFarIHaveSeenIt()
{
    TestBoard board(withoutNewsLimit());
    board.setTime(kNoon + 1h);
    Script s(u"s1"_s);
    const auto until = [&] { return board->session(s.key()).seenUntil; };
    board->apply({own(s, kNoon)});
    QCOMPARE(until(), kNoTime); // never
    board->apply({s.tool(kNoon + 5min), seen(s, kNoon + 6min, kNoon + 5min)});
    QCOMPARE(until(), kNoon + 5min);
    board->apply({s.turnEnd(kNoon + 7min), s.turn(kNoon + 8min)});
    QCOMPARE(until(), kNoon + 8min);
    board->apply({s.tool(kNoon + 9min), seen(s, kNoon + 10min, kNoon + 9min)});
    QCOMPARE(until(), kNoon + 9min);
    // A summary comes after the turn that it is of, and the details showed it.
    Event summary = s.event(EventType::Summary, kNoon + 12min);
    summary.summary = u"The cart works"_s;
    summary.summarySource = SummarySource::Manual;
    board->apply({s.turnEnd(kNoon + 11min), summary});
    board->handleNoticesOf(s.key());
    QCOMPARE(until(), kNoon + 12min);
}

// Each began its turn at noon, by my prompt, and is looked at an hour later.
void SeenTest::whatIsNews_data()
{
    QTest::addColumn<QList<Event>>("events");
    QTest::addColumn<Time>("since");
    using Events = QList<Event>;
    using enum EventType;
    Script s(u"s1"_s);
    const Time t = kNoon + 10min;

    QTest::newRow("it works") << Events{s.tool(t)} << kNoTime;
    QTest::newRow("it asks") << Events{s.ask(t, u"May I?"_s)} << t;
    QTest::newRow("it asks at its end") << Events{s.question(t, u"Which?"_s)} << t;
    QTest::newRow("it may ask") << Events{s.call(t)} << t + 20s;
    QTest::newRow("it asked, and goes on by itself")
        << Events{s.question(t, u"Which?"_s), own(s, t + 1min)} << kNoTime;
    QTest::newRow("it asks while work goes on, for too long")
        << Events{s.subagent(SubagentStart, t - 1min, u"a1"_s), s.questionMeanwhile(t, u"Which?"_s)}
        << t + 20min;
    QTest::newRow("it asks, and the work is over")
        << Events{s.subagent(SubagentStart, t - 1min, u"a1"_s), s.questionMeanwhile(t, u"Which?"_s),
                  s.subagent(SubagentEnd, t + 1min, u"a1"_s)}
        << t + 1min;

    QTest::newRow("it fails") << Events{failed(s, t)} << t;
    QTest::newRow("it fails, and goes on by itself")
        << Events{failed(s, t), own(s, t + 1s), s.tool(t + 1min)} << t;
    QTest::newRow("it fails twice")
        << Events{failed(s, t), own(s, t + 1s), failed(s, t + 1min)} << t;

    QTest::newRow("it finishes") << Events{s.turnEnd(t)} << t;
    QTest::newRow("it finishes, and is closed") << Events{s.turnEnd(t), s.end(t + 2s)} << t;
    QTest::newRow("it ends at work") << Events{s.end(t)} << t;
    QTest::newRow("it finishes, and goes on by itself")
        << Events{s.turnEnd(t), own(s, t + 1min)} << t;
    QTest::newRow("it goes on by itself within the 15 seconds")
        << Events{s.turnEnd(t), own(s, t + 10s)} << kNoTime;
    QTest::newRow("it goes on by itself within the 15 seconds, and finishes")
        << Events{s.turnEnd(t), own(s, t + 10s), s.turnEnd(t + 5min)} << t + 5min;
    QTest::newRow("it finishes, and a new process takes over")
        << Events{s.turnEnd(t), s.end(t + 2s), s.start(t + 5s, u"resume"_s)} << t;
    QTest::newRow("it leaves work in the background") << Events{s.turnEndAtWork(t)} << t + 45min;
    QTest::newRow("it waits on CI") << Events{s.turnEnd(t, u"ci"_s)} << kNoTime;
    QTest::newRow("CI is over") << Events{s.turnEnd(t, u"ci"_s), s.event(CiWaitEnd, t + 5min)}
                                << t + 5min;

    QTest::newRow("I break it off") << Events{brokenOff(s, t)} << kNoTime;
    QTest::newRow("I break it off, and what it began ends")
        << Events{s.subagent(SubagentStart, t - 1min, u"a1"_s), brokenOff(s, t),
                  s.subagent(SubagentEnd, t + 1min, u"a1"_s)}
        << kNoTime;

    // My prompt is from before the report, and the turn after it is a report too.
    QTest::newRow("it finishes, and then only reports")
        << Events{s.turnEnd(t), report(s, t + 1min), s.turnEnd(t + 2min)} << t;
    QTest::newRow("it still reports")
        << Events{s.turnEnd(t), report(s, t + 5s), s.tool(t + 1min)} << t;
    QTest::newRow("it only reports")
        << Events{brokenOff(s, t), report(s, t + 1min), s.turnEnd(t + 2min)} << kNoTime;
    QTest::newRow("a summary comes") << Events{s.summary(t, u"Adding a cart"_s)} << kNoTime;
}

void SeenTest::whatIsNews()
{
    QFETCH(const QList<Event>, events);
    QFETCH(const Time, since);
    // Silence is no news: with it the session would be stuck, and nothing else.
    TestBoard board(withoutNewsLimit());
    Script s(u"first"_s);
    Event prompt = s.turn(kNoon);
    prompt.sessionId = u"s1"_s;
    board->apply({prompt});
    for (const Event &event : events) {
        board.setTime(std::max(board.time(), event.time));
        board->apply({event});
    }
    tickAt(board, kNoon + 1h);
    QCOMPARE(board->session(u"claude:s1"_s).unseenSince, since);
    QCOMPARE(board->session(u"claude:s1"_s).isUnseen(), isSet(since));

    // The same when all of it comes at once and in another order, as after a day offline.
    TestBoard later(withoutNewsLimit());
    later.setTime(kNoon + 1h);
    for (auto event = events.crbegin(); event != events.crend(); ++event)
        later->apply({*event});
    later->apply({prompt});
    QCOMPARE(later->session(u"claude:s1"_s).unseenSince, since);
}

// Each has a failed turn at noon and a minute, after which the agent went on by itself, and then
// asks me something.
void SeenTest::whatMakesItSeen_data()
{
    using Act = std::function<void(TestBoard &, Script &)>;
    QTest::addColumn<Act>("act");
    QTest::addColumn<Time>("left"); // the oldest news after that
    const Time t = kNoon + 3min;
    const Time failure = kNoon + 1min;

    const auto event = [](const std::function<Event(Script &)> &make) {
        return Act([make](TestBoard &board, Script &s) { board->apply({make(s)}); });
    };
    QTest::newRow("nothing") << Act([](TestBoard &, Script &) {}) << failure;
    QTest::newRow("my prompt") << event([t](Script &s) { return s.turn(t); }) << kNoTime;
    QTest::newRow("my answer") << event([t](Script &s) { return ran(s, t, u"Bash"_s); }) << kNoTime;
    QTest::newRow("another tool that ran meanwhile")
        << event([t](Script &s) { return ran(s, t, u"Read"_s); }) << failure;
    QTest::newRow("breaking it off")
        << event([t](Script &s) { return brokenOff(s, t); }) << kNoTime;
    QTest::newRow("the agent's own prompt")
        << event([t](Script &s) { return own(s, t); }) << failure;
    QTest::newRow("a report") << event([t](Script &s) { return report(s, t); }) << failure;
    QTest::newRow("its notification, details, page or terminal")
        << Act([](TestBoard &board, Script &s) { board->handleNoticesOf(s.key()); }) << kNoTime;
    QTest::newRow("another session's")
        << Act([](TestBoard &board, Script &) { board->handleNoticesOf(u"claude:other"_s); })
        << failure;
    QTest::newRow("setting it aside") << Act([](TestBoard &board, Script &s) {
        board->setAside(s.key(), board->session(s.key()).wait);
    }) << kNoTime;
    QTest::newRow("a switch") << Act([](TestBoard &board, Script &s) {
        board->setSwitches(s.key(), {{u"ongoing"_s, true}});
    }) << failure;
    QTest::newRow("bringing it back from the archive") << Act([](TestBoard &board, Script &s) {
        board->setArchived(s.key(), true);
        QCOMPARE(unseen(board, s), kNoTime);
        board->setArchived(s.key(), false);
    }) << kNoTime;
    QTest::newRow("a look in the agent's app")
        << event([t](Script &s) { return seen(s, t, kNoon + 2min); }) << kNoTime;
    QTest::newRow("a look in the agent's app at what was before the question")
        << event([t](Script &s) { return seen(s, t, kNoon + 90s); }) << kNoon + 2min;
    QTest::newRow("a look in the agent's app before all of it")
        << event([t](Script &s) { return seen(s, t, kNoon + 30s); }) << failure;
}

void SeenTest::whatMakesItSeen()
{
    QFETCH(const std::function<void(TestBoard &, Script &)>, act);
    QFETCH(const Time, left);
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), failed(s, kNoon + 1min), own(s, kNoon + 1min + 1s),
                  approval(s, kNoon + 2min, u"Bash"_s)});
    tickAt(board, kNoon + 3min);
    QCOMPARE(unseen(board, s), kNoon + 1min);
    act(board, s);
    QCOMPARE(unseen(board, s), left);
    board.reopen();
    QCOMPARE(unseen(board, s), left);
}

// I closed its notification, which does not say that I looked at the session.
void SeenTest::aSingleNoticeSaysNothing()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon + 1min, u"May I?"_s)});
    tickAt(board, kNoon + 2min);
    const QList<Notice> notices = board->noticesAfter(0);
    QCOMPARE(notices.size(), 1);
    board->handleNotices({notices.first().id});
    QCOMPARE(unseen(board, s), kNoon + 1min);
    board->handleNoticesOf(s.key()); // also without a notice that is open
    QCOMPARE(unseen(board, s), kNoTime);
}

void SeenTest::aSecondQuestionIsNewAgain()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board.setTime(kNoon + 5min);
    board->apply({s.turn(kNoon), s.ask(kNoon + 1min, u"May I?"_s, u"a1"_s)});
    board->handleNoticesOf(s.key());
    board->apply({s.ask(kNoon + 2min, u"May I?"_s, u"a1"_s)}); // only says it again
    QCOMPARE(unseen(board, s), kNoTime);
    board->apply({s.ask(kNoon + 3min, u"And I?"_s, u"a2"_s)});
    QCOMPARE(unseen(board, s), kNoon + 3min);
}

// It is no news before the work beside it is over.
void SeenTest::aQuestionThatCanWait()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.subagent(EventType::SubagentStart, kNoon + 1min, u"a1"_s),
                  s.questionMeanwhile(kNoon + 2min, u"Which?"_s)});
    tickAt(board, kNoon + 10min);
    QCOMPARE(board->session(s.key()).state, SessionState::Background);
    QCOMPARE(unseen(board, s), kNoTime);
    board->apply({s.subagent(EventType::SubagentEnd, kNoon + 10min, u"a1"_s)});
    QCOMPARE(unseen(board, s), kNoon + 10min);
}

// By a timer of its own, and nobody has to ask.
void SeenTest::aFinishIsNewsAtItsMoment()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    QVERIFY(!board->untilNextNews());
    board.setTime(kNoon + 1min);
    board->apply({s.turnEnd(kNoon + 1min)});
    QVERIFY(board->untilNextNews() == 15s);
    const QSignalSpy changed(&*board, &Board::sessionsChanged);
    const QSignalSpy activity(&*board, &Board::activityChanged);
    tickAt(board, kNoon + 1min + 14s);
    QCOMPARE(changed.count(), 0);
    QVERIFY(board->untilNextNews() == 1s);
    tickAt(board, kNoon + 1min + 15s);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(changed.first().first().value<QSet<QString>>(), QSet<QString>{s.key()});
    QCOMPARE(activity.count(), 0);
    QCOMPARE(unseen(board, s), kNoon + 1min);
    QVERIFY(!board->untilNextNews());
    tickAt(board, kNoon + 1min + 30s);
    QCOMPARE(changed.count(), 1); // once
    // A look tells it too, and a second one has nothing to tell.
    board->handleNoticesOf(s.key());
    board->handleNoticesOf(s.key());
    QCOMPARE(changed.count(), 2);
    board->apply({seen(s, kNoon + 1min + 30s, kNoon + 1min)});
    QCOMPARE(changed.count(), 2);
}

void SeenTest::aLookWithinThe15SecondsCounts()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.turnEnd(kNoon + 1min)});
    board.setTime(kNoon + 1min + 5s);
    board->handleNoticesOf(s.key());
    QVERIFY(!board->untilNextNews());
    tickAt(board, kNoon + 2min);
    QCOMPARE(unseen(board, s), kNoTime);
}

// The last event that I have seen can be the news itself. One a moment later is new.
void SeenTest::newsAtTheMomentOfTheLook()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board.setTime(kNoon + 5min);
    board->apply({s.turn(kNoon), s.ask(kNoon + 1min, u"May I?"_s)});
    const Event look = seen(s, kNoon + 2min, kNoon + 1min);
    board->apply({look});
    QCOMPARE(unseen(board, s), kNoTime);
    board->apply({look}); // sent again
    QCOMPARE(unseen(board, s), kNoTime);
    // Both reach the collector together, in either order.
    for (const bool isFirst : {true, false}) {
        TestBoard other(withoutNewsLimit());
        Script o(u"s2"_s);
        other.setTime(kNoon + 5min);
        other->apply({o.turn(kNoon), o.turnEnd(kNoon + 1min), own(o, kNoon + 2min)});
        QList<Event> both{o.ask(kNoon + 3min + 1ms, u"May I?"_s),
                          seen(o, kNoon + 4min, kNoon + 3min)};
        if (isFirst)
            both.swapItemsAt(0, 1);
        other->apply(both);
        QCOMPARE(unseen(other, o), kNoon + 3min + 1ms);
    }
}

void SeenTest::aLateEventBringsNothingOldBack()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board.setTime(kNoon + 10min);
    const Event late = failed(s, kNoon + 2min);
    const Event lateFinish = s.turnEnd(kNoon + 7min);
    board->apply({s.turn(kNoon), own(s, kNoon + 5min), s.tool(kNoon + 6min)});
    board->handleNoticesOf(s.key());
    board->apply({late});
    QCOMPARE(unseen(board, s), kNoTime);
    // From after what the board showed then, so I have not seen it.
    board->apply({lateFinish});
    QCOMPARE(unseen(board, s), kNoon + 7min);
    // My prompt that comes late says that I have.
    board->apply({s.turn(kNoon + 8min)});
    QCOMPARE(unseen(board, s), kNoTime);
}

void SeenTest::aLateLookNeverGoesBack()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board.setTime(kNoon + 10min);
    board->apply(
        {s.turn(kNoon), failed(s, kNoon + 1min), own(s, kNoon + 2min), failed(s, kNoon + 3min)});
    board->apply({seen(s, kNoon + 4min, kNoon + 3min), seen(s, kNoon + 5min, kNoon + 1min)});
    QCOMPARE(unseen(board, s), kNoTime);
    board->apply({seen(s, kNoon + 6min, kNoon + 30s)});
    QCOMPARE(unseen(board, s), kNoTime);
}

void SeenTest::aClockThatIsAheadOrBehind()
{
    for (const auto off : {std::chrono::minutes(5), std::chrono::minutes(-5)}) {
        TestBoard board(withoutNewsLimit());
        Script s(u"s1"_s);
        const Time start = kNoon + off;
        board->apply({s.turn(start), failed(s, start + 1min)});
        board.setTime(kNoon + 2min);
        QCOMPARE(unseen(board, s), start + 1min);
        board->handleNoticesOf(s.key());
        QCOMPARE(unseen(board, s), kNoTime);
        // What comes next is new, whichever clock is right.
        board.setTime(kNoon + 3min);
        board->apply({s.ask(start + 3min, u"May I?"_s)});
        QCOMPARE(unseen(board, s), start + 3min);
        board->apply({seen(s, start + 3min + 1s, start + 3min)});
        QCOMPARE(unseen(board, s), kNoTime);
    }
}

// Its events count with the time they arrived, and its looks not at all: they name other times.
void SeenTest::aClockThatIsFarAhead()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    const Time ahead = kNoon + 24h;
    board->apply({s.turn(ahead), failed(s, ahead + 1s)});
    const Time since = unseen(board, s);
    QVERIFY(since >= kNoon && since < kNoon + 1s);
    board->apply({seen(s, ahead + 1min, ahead + 1s)});
    QCOMPARE(unseen(board, s), since);
    // Nothing of the time ahead is seen by now.
    board->handleNoticesOf(s.key());
    board.setTime(kNoon + 1min);
    board->apply({own(s, ahead + 1min), failed(s, ahead + 1min + 1s)});
    QVERIFY(unseen(board, s) >= kNoon + 1min);
}

void SeenTest::aLookIsNoSignOfLife()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.turnEnd(kNoon + 1min)});
    tickAt(board, kNoon + 5min);
    const QJsonObject before = withoutTheMark(board->session(s.key()));
    const qint64 events = board.store().eventCount();
    board->apply({seen(s, kNoon + 5min, kNoon + 1min)});
    QCOMPARE(withoutTheMark(board->session(s.key())), before);
    QCOMPARE(board.store().eventCount(), events);
    // Nor does it bring the session back, or keep it there for longer.
    board->setArchived(s.key(), true);
    board->apply({seen(s, kNoon + 5min, kNoon + 4min)});
    QVERIFY(board->session(s.key()).archived);
}

void SeenTest::aLookAtASessionThatIsNotKnown()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    const QSignalSpy changed(&*board, &Board::sessionsChanged);
    board.setTime(kNoon + 5min);
    QVERIFY(board->apply({seen(s, kNoon + 2min, kNoon + 1min)}).isEmpty());
    QVERIFY(board->sessions(true).isEmpty());
    QVERIFY(board.store().sessions().isEmpty());
    QCOMPARE(changed.count(), 0);
    // The session is new once its events come.
    board->apply({s.turn(kNoon), failed(s, kNoon + 1min)});
    QCOMPARE(unseen(board, s), kNoon + 1min);
}

void SeenTest::aLookAndItsSessionInOneBatch()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board.setTime(kNoon + 5min);
    board->apply({s.turn(kNoon), failed(s, kNoon + 1min), seen(s, kNoon + 2min, kNoon + 1min)});
    QCOMPARE(unseen(board, s), kNoTime);
    board.reopen();
    QCOMPARE(unseen(board, s), kNoTime);
}

void SeenTest::staysAfterARestart()
{
    TestBoard board(withoutNewsLimit());
    Script looked(u"s1"_s), left(u"s2"_s), soon(u"s3"_s);
    board->apply({looked.turn(kNoon), failed(looked, kNoon + 1min), left.turn(kNoon),
                  failed(left, kNoon + 1min), own(left, kNoon + 2min), soon.turn(kNoon),
                  soon.turnEnd(kNoon + 2min)});
    board.setTime(kNoon + 2min);
    board->handleNoticesOf(looked.key());
    board.reopen();
    QCOMPARE(unseen(board, looked), kNoTime);
    QCOMPARE(unseen(board, left), kNoon + 1min);
    QVERIFY(board->untilNextNews() == 15s);
    tickAt(board, kNoon + 3min);
    QCOMPARE(unseen(board, soon), kNoon + 2min);
}

// What is news, and what I have seen, stays when the events are gone.
void SeenTest::outlivesTheLog()
{
    TestBoard board(withoutNewsLimit());
    Script finished(u"s1"_s), wentOn(u"s2"_s), looked(u"s3"_s), broken(u"s4"_s), answered(u"s5"_s);
    board.setTime(kNoon + 5min);
    for (Script *s : {&finished, &wentOn, &looked, &broken, &answered})
        board->apply({s->turn(kNoon), failed(*s, kNoon + 1min), own(*s, kNoon + 1min + 1s)});
    board->apply({finished.turnEnd(kNoon + 2min), wentOn.turnEnd(kNoon + 2min),
                  own(wentOn, kNoon + 3min), looked.turnEnd(kNoon + 2min),
                  brokenOff(broken, kNoon + 2min), approval(answered, kNoon + 2min, u"Bash"_s),
                  ran(answered, kNoon + 3min, u"Bash"_s)});
    board->handleNoticesOf(looked.key());
    board->apply({seen(wentOn, kNoon + 5min, kNoon + 1min)});
    for (const Script &s : {finished, wentOn, looked, broken, answered}) // on the board for good
        board->setSwitches(s.key(), {{u"ongoing"_s, true}});
    const auto check = [&] {
        QCOMPARE(unseen(board, finished), kNoon + 1min);
        QCOMPARE(unseen(board, wentOn), kNoon + 2min);
        QCOMPARE(unseen(board, looked), kNoTime);
        QCOMPARE(unseen(board, broken), kNoTime);
        QCOMPARE(unseen(board, answered), kNoTime);
    };
    check();
    board.setTime(kNoon + 24h * 40);
    while (board->prune()) {
    }
    QCOMPARE(board.store().eventCount(), 0);
    check();
    board.reopen();
    check();
}

// An agent that wakes up again and again does not push out what I have not seen.
void SeenTest::theOldestStaysThroughManyTurns()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board.setTime(kNoon + 3h);
    QList<Event> events{s.turn(kNoon), s.turnEnd(kNoon + 1min)};
    for (int i = 0; i < 100; ++i) {
        const Time time = kNoon + 2min + i * 1min;
        events << own(s, time) << s.turnEnd(time + 55s); // each rests for 5 seconds
    }
    board->apply(events);
    QCOMPARE(unseen(board, s), kNoon + 1min);
}

void SeenTest::aDatabaseFromBefore()
{
    TestBoard board(withoutNewsLimit());
    Script waits(u"s1"_s), finished(u"s2"_s), reported(u"s3"_s);
    const Event late = failed(finished, kNoon + 1min);
    board.setTime(kNoon + 5min);
    board->apply({waits.turn(kNoon), waits.ask(kNoon + 1min, u"May I?"_s), finished.turn(kNoon),
                  finished.turnEnd(kNoon + 2min), reported.summary(kNoon, u"Adding a cart"_s)});
    QCOMPARE(unseen(board, waits), kNoon + 1min);
    // As version 20 left it.
    for (const QString &column : {u"until"_s, u"at"_s, u"changed"_s, u"unsent"_s})
        board.run(u"ALTER TABLE sessions DROP COLUMN seen_%1"_s.arg(column));
    for (const QString &column : {u"title"_s, u"title_at"_s, u"title_changed"_s, u"title_unsent"_s})
        board.run(u"ALTER TABLE sessions DROP COLUMN "_s + column);
    board.run(u"DROP TABLE check_runs"_s);
    board.run(u"PRAGMA user_version = 20"_s);
    for (int opened = 0; opened < 2; ++opened) {
        board.reopen();
        QCOMPARE(unseen(board, waits), kNoTime);
        QCOMPARE(unseen(board, finished), kNoTime);
        QCOMPARE(board->session(waits.key()).state, SessionState::NeedsInput);
    }
    board->apply({late});
    QCOMPARE(unseen(board, finished), kNoTime);
    // What comes from now on is new, and so is a session that is.
    Script fresh(u"s4"_s);
    board->apply({own(finished, kNoon + 3min), failed(finished, kNoon + 4min), fresh.turn(kNoon),
                  failed(fresh, kNoon + 1min)});
    board.reopen();
    QCOMPARE(unseen(board, finished), kNoon + 4min);
    QCOMPARE(unseen(board, fresh), kNoon + 1min);
}

void SeenTest::mutedHidesItAndOnHoldDoesNot()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.turnEnd(kNoon + 1min)});
    tickAt(board, kNoon + 2min);
    board->setAttention(s.key(), u"muted"_s, {});
    QCOMPARE(unseen(board, s), kNoTime);
    board->apply({own(s, kNoon + 2min), failed(s, kNoon + 3min)});
    QCOMPARE(unseen(board, s), kNoTime);
    QVERIFY(!board->untilNextNews());
    // It is there again when I end the level, as I have not looked.
    board->setAttention(s.key(), u"normal"_s, {});
    QCOMPARE(unseen(board, s), kNoon + 1min);
    // Nothing waited for me, so the level says nothing of whether I looked.
    board->apply({own(s, kNoon + 3min + 1s)});
    board->setAttention(s.key(), u"on_hold"_s, {});
    QCOMPARE(unseen(board, s), kNoon + 1min);
    // My prompt ends a level, and sees all.
    board->setAttention(s.key(), u"muted"_s, {});
    board->apply({s.turn(kNoon + 4min)});
    QVERIFY(!board->session(s.key()).attention);
    QCOMPARE(unseen(board, s), kNoTime);
}

void SeenTest::goesByTheTableOfLevels()
{
    AttentionTable table = AttentionTable::builtIn();
    table.levels.append({.choice = {.id = u"quiet"_s, .name = u"Quiet"_s, .about = {}, .icon = {}},
                         .hidesNews = true});
    TestBoard board(withoutNewsLimit(), QTimeZone::UTC, {}, table);
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), failed(s, kNoon + 1min)});
    board->setAttention(s.key(), u"quiet"_s, {});
    QCOMPARE(unseen(board, s), kNoTime);
}

// As with Set Aside, the question that I put off is no news.
void SeenTest::onHoldSetsTheQuestionAside()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board.setTime(kNoon + 5min);
    board->apply({s.turn(kNoon), s.ask(kNoon + 1min, u"May I?"_s, u"a1"_s)});
    board->setAttention(s.key(), u"on_hold"_s, {});
    QCOMPARE(unseen(board, s), kNoTime);
    board.reopen();
    QCOMPARE(unseen(board, s), kNoTime);
    board->apply({s.ask(kNoon + 2min, u"And I?"_s, u"a2"_s)});
    QCOMPARE(unseen(board, s), kNoon + 2min);
}

void SeenTest::archivedShowsNone()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), failed(s, kNoon + 1min)});
    QCOMPARE(unseen(board, s), kNoon + 1min);
    const Time later = kNoon + 24h * 8;
    const QSignalSpy changed(&*board, &Board::sessionsChanged);
    tickAt(board, later); // by the clock
    QVERIFY(board->session(s.key()).archived);
    QCOMPARE(unseen(board, s), kNoTime);
    const qsizetype told = changed.count();
    tickAt(board, later + 1s);
    QCOMPARE(changed.count(), told);
    // What brings itself back was not looked at.
    board->apply({own(s, later)});
    QCOMPARE(unseen(board, s), kNoon + 1min);
}

// Nobody looked for a day, which makes it no less new.
void SeenTest::aStaleOneStaysUnseen()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.turnEnd(kNoon + 1min)});
    tickAt(board, kNoon + 24h);
    QVERIFY(board->session(s.key()).stale);
    QCOMPARE(unseen(board, s), kNoon + 1min);
}

// By the rule "new_badge", and by a timer of its own.
void SeenTest::isNewsForAMinute_data()
{
    QTest::addColumn<Event>("event");
    QTest::addColumn<std::chrono::milliseconds>("after"); // until it is news
    Script s(u"s1"_s);
    s.turn(kNoon); // that of the test, so that no other event has its ID
    const Time t = kNoon + 10min;
    QTest::newRow("it fails") << failed(s, t) << 0ms;
    QTest::newRow("it asks") << s.ask(t, u"May I?"_s) << 0ms;
    QTest::newRow("it finishes") << s.turnEnd(t) << std::chrono::milliseconds(15s);
}

void SeenTest::isNewsForAMinute()
{
    QFETCH(const Event, event);
    QFETCH(const std::chrono::milliseconds, after);
    const Time from = event.time + after;
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    board.setTime(event.time);
    board->apply({event});
    tickAt(board, from);
    QCOMPARE(unseen(board, s), event.time);
    QVERIFY(board->untilNextNews() == 1min);
    const SessionState state = board->session(s.key()).state;
    const QSignalSpy changed(&*board, &Board::sessionsChanged);
    tickAt(board, from + 59s);
    QCOMPARE(unseen(board, s), event.time);
    QCOMPARE(changed.count(), 0);
    QVERIFY(board->untilNextNews() == 1s);
    tickAt(board, from + 1min);
    QCOMPARE(unseen(board, s), kNoTime);
    QCOMPARE(changed.count(), 1); // the apps are told
    QVERIFY(!board->untilNextNews());
    // Only the badge goes: I have still not looked, and it still waits.
    QCOMPARE(board->session(s.key()).state, state);
    QCOMPARE(board->session(s.key()).seenUntil, kNoon);
}

void SeenTest::eachNewsHasItsOwnMinute()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    board.setTime(kNoon + 1min);
    board->apply({s.ask(kNoon + 1min, u"May I?"_s, u"a1"_s)});
    board.setTime(kNoon + 1min + 40s);
    board->apply({s.ask(kNoon + 1min + 40s, u"And I?"_s, u"a2"_s)});
    QCOMPARE(unseen(board, s), kNoon + 1min);
    tickAt(board, kNoon + 2min);
    QCOMPARE(unseen(board, s), kNoon + 1min + 40s);
    QVERIFY(board->untilNextNews() == 40s);
    tickAt(board, kNoon + 2min + 40s);
    QCOMPARE(unseen(board, s), kNoTime);
}

// Nor when its events come late, as from a laptop that was offline.
void SeenTest::oldNewsIsNoneAfterARestart()
{
    TestBoard board;
    Script s(u"s1"_s), late(u"s2"_s);
    board.setTime(kNoon + 1min);
    board->apply({s.turn(kNoon), failed(s, kNoon + 1min)});
    QCOMPARE(unseen(board, s), kNoon + 1min);
    board.setTime(kNoon + 5min);
    board.reopen();
    QCOMPARE(unseen(board, s), kNoTime);
    board->apply({late.turn(kNoon), failed(late, kNoon + 1min)});
    QCOMPARE(unseen(board, late), kNoTime);
    QVERIFY(!board->untilNextNews());
}

// The same events with and without looks: the board, the counts and the notices are the same.
void SeenTest::changesNothingElse()
{
    TestBoard looked(withoutNewsLimit()), left(withoutNewsLimit());
    NoticeRules all;
    all.error = all.stuck = true;
    looked.startOver(all);
    left.startOver(all);
    Script a(u"s1"_s), b(u"s2"_s), c(u"s3"_s);
    const QList<Event> events{
        a.turn(kNoon),           b.turn(kNoon),
        c.turn(kNoon),           a.ask(kNoon + 1min, u"May I?"_s),
        b.turnEnd(kNoon + 1min), failed(c, kNoon + 2min),
        own(c, kNoon + 3min),    a.ask(kNoon + 4min, u"And this?"_s),
        b.turn(kNoon + 5min),    c.question(kNoon + 6min, u"Which?"_s),
    };
    int looks = 0;
    for (Time time = kNoon; time < kNoon + 40min; time += 5s) {
        for (TestBoard *board : {&looked, &left}) {
            board->setTime(time);
            for (const Event &event : events) {
                if (event.time == time)
                    (*board)->apply({event});
            }
            (*board)->tick();
        }
        for (Script *s : {&a, &b, &c})
            looked->apply({seen(*s, time, time)});
        looks += 3;
        const QList<Session> with = looked->sessions(true);
        const QList<Session> without = left->sessions(true);
        QCOMPARE(with.size(), without.size());
        for (qsizetype i = 0; i < with.size(); ++i) {
            QCOMPARE(with.at(i).unseenSince, kNoTime);
            QCOMPARE(withoutTheMark(with.at(i)), withoutTheMark(without.at(i)));
        }
        QCOMPARE(looked->waitingSessions(), left->waitingSessions());
        const QList<Notice> told = looked->noticesAfter(0);
        QCOMPARE(told, left->noticesAfter(0));
        // One that was opened handles its notices, as before, and says nothing more.
        if (time == kNoon + 2min) {
            looked->handleNoticesOf(a.key());
            left->handleNoticesOf(a.key());
        }
    }
    QVERIFY(looks > 0);
    QVERIFY(!left->noticesAfter(0).isEmpty());
    QVERIFY(isSet(unseen(left, c)));
}

QTEST_GUILESS_MAIN(SeenTest)
#include "tst_seen.moc"
