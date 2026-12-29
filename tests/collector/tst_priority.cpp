#include "TestBoard.h"

#include <QSignalSpy>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

const QString kPriority = u"priority"_s;
const QString kFinished = u"turn_finished"_s;

NoticeRules allOff()
{
    NoticeRules rules;
    rules.needsInput = rules.mayNeedInput = rules.prBlocked = rules.readyToMerge = rules.allMerged =
        false;
    return rules;
}

void prioritize(TestBoard &board, const Script &script)
{
    board->setAttention(script.key(), kPriority, {});
}

// Lets the time pass as the collector does, tick by tick.
void passTo(TestBoard &board, Time time)
{
    while (board.time() < time) {
        board.setTime(std::min<Time>(board.time() + 5s, time));
        board->tick();
    }
}

// What the session tells of, each at its time.
void play(TestBoard &board, const QList<Event> &events)
{
    for (const Event &event : events) {
        passTo(board, event.time);
        board->apply({event});
    }
}

QString levelOf(TestBoard &board, const Script &script)
{
    const Session session = board->session(script.key());
    return session.attention ? session.attention->level : QString();
}

QStringList kindsIn(TestBoard &board)
{
    QStringList kinds;
    const QList<Notice> notices = board->noticesAfter(0);
    for (const Notice &notice : notices)
        kinds.append(notice.kind);
    return kinds;
}

Event report(Script &script, Time time)
{
    Event made = script.turn(time);
    made.forReport = true;
    return made;
}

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

} // namespace

// The level that tells once that a turn finished (docs/collector.md, "A finished turn").
class PriorityTest : public QObject
{
    Q_OBJECT

private slots:
    void tellsOnceAndIsNormalAgain();
    void whatFinishes_data();
    void whatFinishes();
    void othersNeverTell_data();
    void othersNeverTell();
    void tellsOfTheRestAsOfNoOther();
    void aReadyOneWaitsForItsNextTurn();
    void changesNoOrderAndNoCount();
    void restartsBeforeItTells();
    void staysOverAfterARestart();
    void newRulesLoseNothing();
    void outlivesTheLog();
    void aFinishThatComesLateIsTold();
    void aLatePromptAfterItWasToldBringsNothingBack();
    void aLatePromptBeforeItWasToldGoesOn();
    void aFinishThatIDidNotKnowOfIsTold();
    void myPromptAfterAFinishThatNobodyToldEndsIt();
    void aClockThatIsBehindIsTold();
    void aClockThatIsAheadTellsNothingOld();
    void takenBackItIsNotToldLater();
    void aStaleOneIsNotTold();
    void theComputersClaimIt();
    void phonesWaitUntilNobodyIsThere();
    void isTheSameWaitOnTwoCollectors();
};

void PriorityTest::tellsOnceAndIsNormalAgain()
{
    TestBoard board;
    Script s(u"s1"_s);
    // It was running when I set the level.
    play(board, {s.turn(kNoon)});
    passTo(board, kNoon + 1min);
    prioritize(board, s);
    play(board, {s.tool(kNoon + 2min), s.turnEnd(kNoon + 3min)});
    QCOMPARE(levelOf(board, s), kPriority);
    passTo(board, kNoon + 3min + 10s);
    QCOMPARE(kindsIn(board), QStringList());
    QCOMPARE(levelOf(board, s), kPriority);

    QSignalSpy changed(&*board, &Board::sessionsChanged);
    passTo(board, kNoon + 3min + 15s);
    const QList<Notice> notices = board->noticesAfter(0);
    QCOMPARE(notices.size(), 1);
    QCOMPARE(notices.first().kind, kFinished);
    QCOMPARE(notices.first().sessionId, s.key());
    QCOMPARE(notices.first().project, u"example/shop"_s);
    QCOMPARE(notices.first().machine, u"laptop"_s);
    // Whoever follows hears that the turn is news, and that the level is over.
    QCOMPARE(changed.count(), 2);
    QCOMPARE(changed.last().first().value<QSet<QString>>(), QSet<QString>{s.key()});
    QCOMPARE(levelOf(board, s), QString());

    play(board, {s.turn(kNoon + 5min), s.turnEnd(kNoon + 6min), s.end(kNoon + 8min)});
    passTo(board, kNoon + 9min);
    QCOMPARE(kindsIn(board), QStringList{kFinished});

    // The next time that I set it, it does the same again.
    prioritize(board, s);
    play(board, {s.turn(kNoon + 10min), s.turnEnd(kNoon + 11min)});
    passTo(board, kNoon + 12min);
    QCOMPARE(kindsIn(board), (QStringList{kFinished, kFinished}));
    QCOMPARE(levelOf(board, s), QString());
}

// Each session began its turn at noon, and is a priority since a minute later. All are looked at
// four minutes after noon, or later when `at` says so.
void PriorityTest::whatFinishes_data()
{
    using Events = QList<Event>;
    QTest::addColumn<QList<Event>>("events");
    QTest::addColumn<bool>("isTold");
    QTest::addColumn<QStringList>("others"); // the other kinds that are told
    QTest::addColumn<std::chrono::minutes>("at");
    const Time t = kNoon + 2min;
    const QStringList none;
    Script s(u"s1"_s);
    using enum EventType;

    QTest::newRow("a turn that ends") << Events{s.turnEnd(t)} << true << none << 4min;
    QTest::newRow("the session's end") << Events{s.end(t)} << true << none << 4min;
    QTest::newRow("a turn, and the session's end")
        << Events{s.turnEnd(t), s.end(t + 5s)} << true << none << 4min;
    QTest::newRow("a turn, and a new process")
        << Events{s.turnEnd(t), s.end(t + 2s), s.start(t + 5s, u"resume"_s)} << true << none
        << 4min;
    QTest::newRow("a crash, and a new process")
        << Events{s.start(t, u"resume"_s), s.end(t + 30s)} << false << none << 4min;
    QTest::newRow("only the word that it is idle")
        << Events{s.event(TurnIdle, t)} << true << none << 4min;

    QTest::newRow("a subagent goes on")
        << Events{s.subagent(SubagentStart, t - 30s, u"a1"_s), s.turnEnd(t)} << false << none
        << 4min;
    QTest::newRow("a subagent that ends")
        << Events{s.subagent(SubagentStart, t - 30s, u"a1"_s), s.turnEnd(t),
                  s.subagent(SubagentEnd, t + 1min, u"a1"_s)}
        << true << none << 4min;
    QTest::newRow("a command goes on") << Events{s.turnEndAtWork(t)} << false << none << 4min;
    QTest::newRow("a command that ends")
        << Events{s.turnEndAtWork(t), own(s, t + 30s), s.turnEnd(t + 1min)} << true << none << 4min;
    QTest::newRow("a command that went quiet")
        << Events{s.turnEndAtWork(t)} << true << none << 48min;
    QTest::newRow("it waits on CI") << Events{s.turnEnd(t, u"ci"_s)} << false << none << 4min;
    QTest::newRow("CI is over") << Events{s.turnEnd(t, u"ci"_s), s.event(CiWaitEnd, t + 1min)}
                                << true << none << 4min;
    QTest::newRow("it waited on CI for too long")
        << Events{s.turnEnd(t, u"ci"_s)} << true << none << 123min;

    const QStringList question{u"needs_input"_s};
    QTest::newRow("it asks at its end")
        << Events{s.question(t, u"Which?"_s)} << false << question << 4min;
    QTest::newRow("it asks for a permission")
        << Events{s.ask(t, u"May I?"_s)} << false << question << 4min;
    QTest::newRow("it asks, and works on once it has its answer")
        << Events{s.question(t, u"Which?"_s), s.turn(t + 30s), s.turnEnd(t + 1min)} << true
        << question << 4min;
    QTest::newRow("it asks, and is closed")
        << Events{s.question(t, u"Which?"_s), s.end(t + 30s)} << true << question << 4min;
    QTest::newRow("it asks while work goes on")
        << Events{s.subagent(SubagentStart, t - 30s, u"a1"_s), s.questionMeanwhile(t, u"Which?"_s)}
        << false << none << 4min;

    const QStringList error{u"error"_s};
    QTest::newRow("it fails") << Events{s.event(TurnError, t)} << false << error << 4min;
    QTest::newRow("it fails, and is tried again")
        << Events{s.event(TurnError, t), s.turn(t + 30s), s.turnEnd(t + 1min)} << true << error
        << 4min;

    QTest::newRow("I break it off") << Events{brokenOff(s, t)} << false << none << 4min;
    QTest::newRow("I break it off and close it")
        << Events{brokenOff(s, t), s.end(t + 5s)} << false << none << 4min;
    QTest::newRow("I break it off, and what it began ends")
        << Events{s.subagent(SubagentStart, t - 30s, u"a1"_s), brokenOff(s, t),
                  s.subagent(SubagentEnd, t + 30s, u"a1"_s)}
        << false << none << 4min;
    QTest::newRow("I break it off, and say what I want")
        << Events{brokenOff(s, t), s.turn(t + 5s), s.turnEnd(t + 1min)} << true << none << 4min;

    QTest::newRow("it goes on by itself within the 15 seconds")
        << Events{s.turnEnd(t), own(s, t + 10s)} << false << none << 4min;
    QTest::newRow("it goes on by itself, and ends")
        << Events{s.turnEnd(t), own(s, t + 10s), s.turnEnd(t + 1min)} << true << none << 4min;
    QTest::newRow("I go on within the 15 seconds")
        << Events{s.turnEnd(t), s.turn(t + 10s)} << false << none << 4min;

    QTest::newRow("it reports meanwhile")
        << Events{report(s, t), s.tool(t + 5s)} << false << none << 4min;
    QTest::newRow("it is asked for a report before its turn ends")
        << Events{report(s, t), s.tool(t + 5s), s.turnEnd(t + 30s)} << true << none << 4min;
    QTest::newRow("it reports within the 15 seconds")
        << Events{s.turnEnd(t), report(s, t + 5s), s.tool(t + 10s), s.turnEnd(t + 30s)} << true
        << none << 4min;
    QTest::newRow("it still reports")
        << Events{s.turnEnd(t), report(s, t + 5s), s.tool(t + 10s)} << false << none << 4min;
    QTest::newRow("it reports while a subagent goes on, which then ends")
        << Events{s.subagent(SubagentStart, t - 30s, u"a1"_s), s.turnEnd(t), report(s, t + 5s),
                  s.turnEnd(t + 10s), s.subagent(SubagentEnd, t + 30s, u"a1"_s)}
        << true << none << 4min;
    QTest::newRow("I break the report off while a subagent goes on, which then ends")
        << Events{s.subagent(SubagentStart, t - 30s, u"a1"_s), s.turnEnd(t), report(s, t + 5s),
                  brokenOff(s, t + 10s), s.subagent(SubagentEnd, t + 30s, u"a1"_s)}
        << true << none << 4min;
}

void PriorityTest::whatFinishes()
{
    QFETCH(const QList<Event>, events);
    QFETCH(const bool, isTold);
    QFETCH(const QStringList, others);
    QFETCH(const std::chrono::minutes, at);
    TestBoard board;
    Script s(u"s1"_s);
    Event first = s.turn(kNoon);
    first.id = u"first"_s;
    play(board, {first});
    passTo(board, kNoon + 1min);
    prioritize(board, s);
    play(board, events);
    passTo(board, kNoon + at);
    QCOMPARE(kindsIn(board), others + (isTold ? QStringList{kFinished} : QStringList()));
    QCOMPARE(levelOf(board, s), isTold ? QString() : kPriority);
}

void PriorityTest::othersNeverTell_data()
{
    QTest::addColumn<QString>("level");
    for (const QString &level : {u"normal"_s, u"on_hold"_s, u"muted"_s})
        QTest::newRow(qPrintable(level)) << level;
}

void PriorityTest::othersNeverTell()
{
    QFETCH(const QString, level);
    TestBoard board;
    Script s(u"s1"_s);
    play(board, {s.turn(kNoon)});
    board->setAttention(s.key(), level, {});
    play(board, {s.turnEnd(kNoon + 1min), s.end(kNoon + 5min)});
    passTo(board, kNoon + 6min);
    QCOMPARE(kindsIn(board), QStringList());
}

// Also with every kind off, and it lasts through all of them.
void PriorityTest::tellsOfTheRestAsOfNoOther()
{
    TestBoard board(Rules(), QTimeZone::UTC, allOff());
    Script s(u"s1"_s), other(u"s2"_s);
    play(board, {s.turn(kNoon), other.turn(kNoon)});
    prioritize(board, s);
    play(board, {s.event(EventType::TurnError, kNoon + 3min),
                 other.event(EventType::TurnError, kNoon + 3min)});
    play(board, {s.turn(kNoon + 5min), other.turn(kNoon + 5min), s.ask(kNoon + 6min, u"And now?"_s),
                 other.ask(kNoon + 6min, u"And now?"_s)});
    passTo(board, kNoon + 7min);
    play(board, {s.tool(kNoon + 7min), other.tool(kNoon + 7min)});
    passTo(board, kNoon + 28min);
    play(board, {s.turnEnd(kNoon + 29min), other.turnEnd(kNoon + 29min)});
    passTo(board, kNoon + 30min);
    QCOMPARE(kindsIn(board), (QStringList{u"error"_s, u"needs_input"_s, u"stuck"_s, kFinished}));
    const QList<Notice> notices = board->noticesAfter(0);
    for (const Notice &notice : notices)
        QCOMPARE(notice.sessionId, s.key());
    QCOMPARE(levelOf(board, s), QString());
}

void PriorityTest::aReadyOneWaitsForItsNextTurn()
{
    TestBoard board;
    Script s(u"s1"_s), soon(u"s2"_s);
    play(board, {s.turn(kNoon), s.turnEnd(kNoon + 1min)});
    passTo(board, kNoon + 1min + 5s); // within the 15 seconds
    prioritize(board, s);
    passTo(board, kNoon + 5min);
    QCOMPARE(kindsIn(board), QStringList());
    QCOMPARE(levelOf(board, s), kPriority);
    // A report is no turn of its own.
    play(board, {report(s, kNoon + 5min), s.tool(kNoon + 6min), s.turnEnd(kNoon + 7min),
                 s.summary(kNoon + 7min, u"All done"_s)});
    passTo(board, kNoon + 8min);
    QCOMPARE(kindsIn(board), QStringList());
    QCOMPARE(levelOf(board, s), kPriority);
    // Nor is its end, as its last turn finished before.
    play(board, {s.end(kNoon + 9min), s.start(kNoon + 10min, u"resume"_s)});
    passTo(board, kNoon + 11min);
    QCOMPARE(kindsIn(board), QStringList());
    play(board, {s.turn(kNoon + 12min), s.turnEnd(kNoon + 13min)});
    passTo(board, kNoon + 14min);
    QCOMPARE(kindsIn(board), QStringList{kFinished});
}

void PriorityTest::changesNoOrderAndNoCount()
{
    TestBoard board;
    Script s(u"s1"_s), other(u"s2"_s);
    play(board, {s.turn(kNoon), other.turn(kNoon + 1min)});
    const auto order = [&board] {
        QStringList ids;
        const QList<Session> sessions = board->sessions(false);
        for (const Session &session : sessions)
            ids.append(session.id);
        return ids;
    };
    const QStringList before = order();
    prioritize(board, s);
    QCOMPARE(order(), before);
    QVERIFY(!dependsOnMe(board->session(s.key())));
    QVERIFY(!board->session(s.key()).attention->dimmed);
    QVERIFY(!board->session(s.key()).attention->held);
    QVERIFY(!board->isKept(s.key()));
    play(board, {s.ask(kNoon + 2min, u"May I?"_s)});
    QVERIFY(dependsOnMe(board->session(s.key())));
    QCOMPARE(board->waitingSessions().needInput, QStringList{s.key()});
    play(board, {s.tool(kNoon + 3min), s.turnEnd(kNoon + 4min)});
    passTo(board, kNoon + 5min);
    QVERIFY(!dependsOnMe(board->session(s.key()))); // that it finished asks nothing
    QCOMPARE(board->waitingSessions(), Board::WaitingSessions());
}

void PriorityTest::restartsBeforeItTells()
{
    TestBoard board;
    Script s(u"s1"_s);
    play(board, {s.turn(kNoon)});
    prioritize(board, s);
    play(board, {s.turnEnd(kNoon + 1min)});
    passTo(board, kNoon + 1min + 5s);
    board.reopen();
    QCOMPARE(levelOf(board, s), kPriority);
    passTo(board, kNoon + 1min + 10s);
    QCOMPARE(kindsIn(board), QStringList());
    // Also when it is off at the moment itself.
    board.reopen();
    board.setTime(kNoon + 20min);
    board->tick();
    QCOMPARE(kindsIn(board), QStringList{kFinished});
    QCOMPARE(levelOf(board, s), QString());
}

void PriorityTest::staysOverAfterARestart()
{
    TestBoard board;
    Script s(u"s1"_s);
    play(board, {s.turn(kNoon)});
    prioritize(board, s);
    play(board, {s.turnEnd(kNoon + 1min)});
    passTo(board, kNoon + 2min);
    board.reopen();
    QCOMPARE(levelOf(board, s), QString());
    passTo(board, kNoon + 3min);
    play(board, {s.turn(kNoon + 4min), s.turnEnd(kNoon + 5min)});
    passTo(board, kNoon + 6min);
    QCOMPARE(kindsIn(board), QStringList{kFinished});
}

// Another kind that is turned on takes what waits already for seen, but not this one.
void PriorityTest::newRulesLoseNothing()
{
    TestBoard board(Rules(), QTimeZone::UTC, allOff());
    Script s(u"s1"_s);
    play(board, {s.turn(kNoon)});
    prioritize(board, s);
    play(board, {s.turnEnd(kNoon + 1min)});
    board->setRules(Rules(), NoticeRules());
    QCOMPARE(levelOf(board, s), kPriority);
    passTo(board, kNoon + 2min);
    QCOMPARE(kindsIn(board), QStringList{kFinished});
}

void PriorityTest::outlivesTheLog()
{
    TestBoard board;
    Script over(u"s1"_s), working(u"s2"_s), reporting(u"s3"_s);
    board->apply({over.turn(kNoon), working.turn(kNoon), reporting.turn(kNoon),
                  reporting.turnEnd(kNoon + 1s), report(reporting, kNoon + 2s)});
    board.setTime(kNoon + 1min);
    for (const Script &s : {over, working, reporting})
        prioritize(board, s);
    play(board, {over.turnEnd(kNoon + 2min)});
    passTo(board, kNoon + 3min);
    QCOMPARE(kindsIn(board).size(), 1);
    const Time later = kNoon + 24h * 40;
    board.setTime(later);
    while (board->prune()) {
    }
    QCOMPARE(board.store().eventCount(), 0);
    board.reopen();
    QCOMPARE(levelOf(board, over), QString());
    QCOMPARE(levelOf(board, working), kPriority);
    // Each goes on with what it was doing.
    board->apply({working.turnEnd(later), reporting.turnEnd(later)});
    passTo(board, later + 1min);
    const QList<Notice> notices = board->noticesAfter(0);
    QCOMPARE(notices.size(), 1);
    QCOMPARE(notices.first().sessionId, working.key());
    QCOMPARE(levelOf(board, reporting), kPriority);
}

// As from a computer that was offline.
void PriorityTest::aFinishThatComesLateIsTold()
{
    TestBoard board;
    Script s(u"s1"_s);
    play(board, {s.turn(kNoon)});
    prioritize(board, s);
    const Event finish = s.turnEnd(kNoon + 1min);
    passTo(board, kNoon + 10min);
    board->apply({finish});
    passTo(board, kNoon + 10min + 5s);
    QCOMPARE(kindsIn(board), QStringList{kFinished});
    // An event that shows that it was another moment is no new finish.
    board->apply({s.subagent(EventType::SubagentStart, kNoon + 50s, u"a1"_s),
                  s.subagent(EventType::SubagentEnd, kNoon + 2min, u"a1"_s)});
    passTo(board, kNoon + 12min);
    QCOMPARE(kindsIn(board), QStringList{kFinished});
    QCOMPARE(levelOf(board, s), QString());
}

void PriorityTest::aLatePromptAfterItWasToldBringsNothingBack()
{
    TestBoard board;
    Script s(u"s1"_s);
    play(board, {s.turn(kNoon)});
    prioritize(board, s);
    play(board, {s.turnEnd(kNoon + 1min)});
    const Event prompt = s.turn(kNoon + 1min + 5s);
    passTo(board, kNoon + 2min);
    QCOMPARE(kindsIn(board), QStringList{kFinished});
    // It had gone on by then.
    board->apply({prompt});
    QCOMPARE(levelOf(board, s), QString());
    play(board, {s.turnEnd(kNoon + 3min)});
    passTo(board, kNoon + 4min);
    QCOMPARE(kindsIn(board), QStringList{kFinished});
}

void PriorityTest::aLatePromptBeforeItWasToldGoesOn()
{
    TestBoard board;
    Script s(u"s1"_s);
    play(board, {s.turn(kNoon)});
    prioritize(board, s);
    play(board, {s.turnEnd(kNoon + 1min)});
    const Event prompt = s.turn(kNoon + 1min + 1s);
    passTo(board, kNoon + 1min + 10s);
    board->apply({prompt});
    passTo(board, kNoon + 2min);
    QCOMPARE(kindsIn(board), QStringList());
    QCOMPARE(levelOf(board, s), kPriority);
    play(board, {s.turnEnd(kNoon + 3min)});
    passTo(board, kNoon + 4min);
    QCOMPARE(kindsIn(board), QStringList{kFinished});
}

// The board still showed it at work when I set the level, so I do not know that it finished.
void PriorityTest::aFinishThatIDidNotKnowOfIsTold()
{
    TestBoard board;
    Script s(u"s1"_s);
    play(board, {s.turn(kNoon)});
    const Event finish = s.turnEnd(kNoon + 1min);
    passTo(board, kNoon + 2min);
    prioritize(board, s);
    board->apply({finish});
    passTo(board, kNoon + 3min);
    QCOMPARE(kindsIn(board), QStringList{kFinished});
    QCOMPARE(levelOf(board, s), QString());
}

// All of it comes at once, from a computer that was offline. My prompt says that I know.
void PriorityTest::myPromptAfterAFinishThatNobodyToldEndsIt()
{
    for (const bool isMine : {true, false}) {
        TestBoard board;
        Script s(u"s1"_s);
        play(board, {s.turn(kNoon)});
        prioritize(board, s);
        QList<Event> events{s.turnEnd(kNoon + 1min)};
        events.append(isMine ? s.turn(kNoon + 5min) : own(s, kNoon + 5min));
        passTo(board, kNoon + 6min);
        board->apply(events);
        passTo(board, kNoon + 7min);
        QCOMPARE(kindsIn(board), QStringList());
        QCOMPARE(levelOf(board, s), isMine ? QString() : kPriority);
        play(board, {s.turnEnd(kNoon + 8min)});
        passTo(board, kNoon + 9min);
        QCOMPARE(kindsIn(board), isMine ? QStringList() : QStringList{kFinished});
        QCOMPARE(levelOf(board, s), QString());
    }
}

void PriorityTest::aClockThatIsBehindIsTold()
{
    TestBoard board;
    Script s(u"s1"_s);
    // The session's computer is 5 minutes behind the collector's.
    board.setTime(kNoon + 5min);
    board->apply({s.turn(kNoon)});
    prioritize(board, s);
    board.setTime(kNoon + 6min);
    board->apply({s.turnEnd(kNoon + 1min)});
    passTo(board, kNoon + 7min);
    QCOMPARE(kindsIn(board), QStringList{kFinished});
    QCOMPARE(levelOf(board, s), QString());
}

void PriorityTest::aClockThatIsAheadTellsNothingOld()
{
    TestBoard board;
    Script s(u"s1"_s);
    // The session's computer is 5 minutes ahead of the collector's.
    board->apply({s.turn(kNoon + 5min), s.turnEnd(kNoon + 6min)});
    board.setTime(kNoon + 2min);
    prioritize(board, s);
    passTo(board, kNoon + 8min);
    QCOMPARE(kindsIn(board), QStringList());
    QCOMPARE(levelOf(board, s), kPriority);
    board->apply({s.turn(kNoon + 13min), s.turnEnd(kNoon + 14min)});
    passTo(board, kNoon + 15min);
    QCOMPARE(kindsIn(board), QStringList{kFinished});
}

void PriorityTest::takenBackItIsNotToldLater()
{
    for (const QString &level : {u"normal"_s, u"muted"_s}) {
        TestBoard board;
        Script s(u"s1"_s);
        play(board, {s.turn(kNoon)});
        prioritize(board, s);
        play(board, {s.turnEnd(kNoon + 1min)});
        passTo(board, kNoon + 1min + 5s);
        board->setAttention(s.key(), level, {});
        prioritize(board, s);
        passTo(board, kNoon + 5min);
        QCOMPARE(kindsIn(board), QStringList());
        QCOMPARE(levelOf(board, s), kPriority);
    }
}

// The collector was off for most of a day.
void PriorityTest::aStaleOneIsNotTold()
{
    TestBoard board;
    Script s(u"s1"_s);
    play(board, {s.turn(kNoon)});
    prioritize(board, s);
    play(board, {s.turnEnd(kNoon + 1min)});
    board.reopen();
    board.setTime(kNoon + 13h);
    board->tick();
    QCOMPARE(kindsIn(board), QStringList());
    QCOMPARE(levelOf(board, s), kPriority);
}

// "Always" is about the settings of the kinds alone: only the computer in use shows it.
void PriorityTest::theComputersClaimIt()
{
    for (const auto computers : {NoticeRules::Computers::InUse, NoticeRules::Computers::All}) {
        NoticeRules rules = allOff();
        rules.computers = computers;
        TestBoard board(Rules(), QTimeZone::UTC, rules);
        Script s(u"s1"_s);
        play(board, {s.turn(kNoon)});
        prioritize(board, s);
        play(board, {s.ask(kNoon + 1min, u"May I?"_s)});
        passTo(board, kNoon + 2min);
        play(board, {s.tool(kNoon + 2min), s.turnEnd(kNoon + 3min)});
        passTo(board, kNoon + 4min);
        QCOMPARE(kindsIn(board), (QStringList{u"needs_input"_s, kFinished}));
        const QList<Notice> notices = board->noticesAfter(0);
        for (const Notice &notice : notices)
            QCOMPARE(notice.mustClaim, computers == NoticeRules::Computers::InUse);
    }
}

// "Phones only when away" holds back what the level tells of too.
void PriorityTest::phonesWaitUntilNobodyIsThere()
{
    NoticeRules rules = allOff();
    rules.phones = NoticeRules::Phones::Away;
    TestBoard board(Rules(), QTimeZone::UTC, rules);
    Script s(u"s1"_s);
    play(board, {s.turn(kNoon)});
    prioritize(board, s);
    play(board, {s.ask(kNoon + 1min, u"May I?"_s)});
    passTo(board, kNoon + 2min);
    play(board, {s.tool(kNoon + 2min), s.turnEnd(kNoon + 3min)});
    passTo(board, kNoon + 4min);
    const QList<qint64> undecided = board->undecidedForPhones();
    QCOMPARE(undecided.size(), 2);
    QCOMPARE(board->phoneNoticesAfter(0).size(), 0);
    board->decidePhones({{undecided.first(), false}, {undecided.last(), true}});
    const QList<Notice> sent = board->phoneNoticesAfter(0);
    QCOMPARE(sent.size(), 1);
    QCOMPARE(sent.first().kind, kFinished);
}

// So a computer that followed the one and then the other shows it once.
void PriorityTest::isTheSameWaitOnTwoCollectors()
{
    TestBoard first, second;
    Script s(u"s1"_s);
    const QList<Event> events{s.turn(kNoon), s.turnEnd(kNoon + 1min, u"ci"_s),
                              s.event(EventType::CiWaitEnd, kNoon + 2min)};
    play(first, {events.first()});
    play(second, {events.first()});
    prioritize(first, s);
    prioritize(second, s);
    play(first, events.sliced(1));
    // Each finds out by itself that CI is over, a little later here.
    Event later = events.last();
    later.id = u"another"_s;
    later.time += 20s;
    play(second, {events.at(1), later});
    passTo(first, kNoon + 3min);
    passTo(second, kNoon + 3min);
    QCOMPARE(kindsIn(first), QStringList{kFinished});
    QCOMPARE(kindsIn(second), QStringList{kFinished});
    const QString wait = first->noticesAfter(0).first().waitEventId;
    QVERIFY(wait.startsWith(kFinished));
    QCOMPARE(second->noticesAfter(0).first().waitEventId, wait);
}

QTEST_GUILESS_MAIN(PriorityTest)
#include "tst_priority.moc"
