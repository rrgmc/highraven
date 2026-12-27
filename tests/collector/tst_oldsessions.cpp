#include "TestBoard.h"

#include "collector/ForgeStore.h"

#include <QSignalSpy>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr std::chrono::days kYear{365}; // the default of Rules::keepSessions
constexpr std::chrono::days kDay{1};
const QString kLaptop = u"laptop"_s;

// What the collector does each hour, after a tick. Gives how many steps it took.
int cleanUp(TestBoard &board, Time time)
{
    board.setTime(time);
    board->tick();
    int steps = 1;
    while (board->prune())
        ++steps;
    return steps;
}

bool isThere(TestBoard &board, const Script &s)
{
    const QList<Session> all = board->sessions(true);
    return std::ranges::any_of(all, [&s](const Session &session) { return session.id == s.key(); });
}

} // namespace

// The rule keep_sessions (docs/collector.md, "Old sessions").
class OldSessionsTest : public QObject
{
    Q_OBJECT

private slots:
    void deletesWithAllThatBelongsToIt();
    void keepsWhatIsHeld_data();
    void keepsWhatIsHeld();
    void keepsWhatIsNotArchived();
    void bringingBackStartsTheClockAgain();
    void countsAlsoASummary();
    void followsTheLimits_data();
    void followsTheLimits();
    void tellsOnceForAllSteps();
    void refusesALateEvent();
    void startsAnewWhenResumed();
    void waitsForAMarkToBeSent();
    void answersThePrimaryDoesNotKnowIt();
    void ignoresAMarkOfThePrimary();
    void leavesTheHoursAsTheyAre();
};

void OldSessionsTest::deletesWithAllThatBelongsToIt()
{
    Script s(u"s1"_s);
    Script young(u"s2"_s);
    TestBoard board;
    board->apply({s.turn(kNoon), s.ask(kNoon + 1min, u"Which one?"_s)});
    board.setTime(kNoon + 1h);
    board->tick(); // tells of the question, which leaves a row in told_waits
    board->setAttention(s.key(), u"on_hold"_s, u"The vendor"_s);
    board->setAttention(s.key(), u"normal"_s, {});
    ForgeStore forges(board.store());
    QVERIFY(forges.remember(s.key(), u"merged"_s, u"shop#1"_s, kNoon));
    board.setTime(kNoon + 30 * kDay);
    board->apply({young.turn(kNoon + 30 * kDay)});

    QSignalSpy deleted(&*board, &Board::sessionsDeleted);
    cleanUp(board, kNoon + kYear);
    QVERIFY(isThere(board, s)); // since the level ended
    QCOMPARE(deleted.count(), 0);
    cleanUp(board, kNoon + kYear + 1h);
    QVERIFY(!isThere(board, s));
    QVERIFY(isThere(board, young));
    QCOMPARE(deleted.count(), 1);
    QVERIFY_THROWS_EXCEPTION(RequestError, board->session(s.key()));
    QCOMPARE(board.store().sessions().size(), 1);
    QVERIFY(forges.remember(s.key(), u"merged"_s, u"shop#1"_s, kNoon)); // it was forgotten

    board.reopen();
    QVERIFY(!isThere(board, s));
    QVERIFY(isThere(board, young));
    // Nothing more to tell of.
    QSignalSpy again(&*board, &Board::sessionsDeleted);
    cleanUp(board, kNoon + kYear + 2h);
    QCOMPARE(again.count(), 0);
}

void OldSessionsTest::keepsWhatIsHeld_data()
{
    QTest::addColumn<QString>("level");
    QTest::addColumn<QString>("switchId");
    QTest::newRow("on hold") << u"on_hold"_s << QString();
    QTest::newRow("muted") << u"muted"_s << QString();
    QTest::newRow("ongoing") << QString() << u"ongoing"_s;
    QTest::newRow("favorite") << QString() << u"favorite"_s;
}

void OldSessionsTest::keepsWhatIsHeld()
{
    QFETCH(const QString, level);
    QFETCH(const QString, switchId);
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.turn(kNoon), s.turnEnd(kNoon + 1min)});
    if (level.isEmpty())
        board->setSwitches(s.key(), {{switchId, true}});
    else
        board->setAttention(s.key(), level, {});
    board->setArchived(s.key(), true); // which the level does not undo
    cleanUp(board, kNoon + 3 * kYear);
    QVERIFY(isThere(board, s));
    board.reopen();
    cleanUp(board, kNoon + 3 * kYear);
    QVERIFY(isThere(board, s));

    if (level.isEmpty())
        board->setSwitches(s.key(), {{switchId, false}});
    else
        board->setAttention(s.key(), u"normal"_s, {});
    // Only what was just said by hand still waits to be sent.
    cleanUp(board, kNoon + 3 * kYear + 31 * kDay);
    QVERIFY(!isThere(board, s));
}

void OldSessionsTest::keepsWhatIsNotArchived()
{
    Rules rules;
    rules.archiveEnded = rules.archiveIdle = 0ms;
    Script s(u"s1"_s);
    TestBoard board(rules);
    board->apply({s.turn(kNoon), s.end(kNoon + 1min)});
    cleanUp(board, kNoon + 2 * kYear);
    QVERIFY(isThere(board, s));
    board->setArchived(s.key(), true);
    cleanUp(board, kNoon + 2 * kYear + 31 * kDay);
    QVERIFY(!isThere(board, s));
}

void OldSessionsTest::bringingBackStartsTheClockAgain()
{
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.turn(kNoon), s.end(kNoon + 1min)});
    cleanUp(board, kNoon + 300 * kDay);
    board->setArchived(s.key(), false);
    cleanUp(board, kNoon + 600 * kDay);
    QVERIFY(board->session(s.key()).archived); // by the clocks again
    cleanUp(board, kNoon + 300 * kDay + kYear);
    QVERIFY(!isThere(board, s));
}

// It is no sign of life for the other clocks, but its ID is in the log.
void OldSessionsTest::countsAlsoASummary()
{
    Script s(u"s1"_s);
    Script unseen(u"s2"_s); // known from its summary alone
    TestBoard board;
    board->apply({s.turn(kNoon), s.end(kNoon + 1min), unseen.summary(kNoon, u"Older"_s)});
    board.setTime(kNoon + 100 * kDay);
    board->apply({s.summary(kNoon + 100 * kDay, u"Adding a cart"_s)});
    cleanUp(board, kNoon + kYear + 1h);
    QVERIFY(isThere(board, s));
    QVERIFY(!isThere(board, unseen));
    cleanUp(board, kNoon + 100 * kDay + kYear);
    QVERIFY(!isThere(board, s));
}

void OldSessionsTest::followsTheLimits_data()
{
    QTest::addColumn<int>("events");
    QTest::addColumn<int>("sessions");
    QTest::addColumn<int>("keptFor"); // days, 0 for ever
    QTest::newRow("as set") << 35 << 90 << 90;
    QTest::newRow("shorter than the events") << 35 << 2 << 35;
    QTest::newRow("as long as the events") << 35 << 35 << 35;
    QTest::newRow("never") << 35 << 0 << 0;
    QTest::newRow("every event is kept") << 0 << 90 << 0;
}

void OldSessionsTest::followsTheLimits()
{
    QFETCH(const int, events);
    QFETCH(const int, sessions);
    QFETCH(const int, keptFor);
    Rules rules;
    rules.keepEvents = std::chrono::days(events);
    rules.keepSessions = std::chrono::days(sessions);
    QVERIFY(rules.sessionsKeptFor() == std::chrono::days(keptFor));
    Script s(u"s1"_s);
    TestBoard board(rules);
    board->apply({s.turn(kNoon)});
    const std::chrono::days limit{keptFor == 0 ? 5000 : keptFor};
    cleanUp(board, kNoon + limit - 1h);
    QVERIFY(isThere(board, s));
    // With both limits the same, its last events go in the same step.
    cleanUp(board, kNoon + limit + 1h);
    QCOMPARE(isThere(board, s), keptFor == 0);
}

void OldSessionsTest::tellsOnceForAllSteps()
{
    TestBoard board;
    QList<Event> events;
    for (int i = 0; i < 250; ++i)
        events.append(Script(u"s%1"_s.arg(i)).turn(kNoon));
    board->apply(events);
    cleanUp(board, kNoon + 100 * kDay); // the events
    QSignalSpy deleted(&*board, &Board::sessionsDeleted);
    QCOMPARE(cleanUp(board, kNoon + kYear), 3);
    QCOMPARE(deleted.count(), 1);
    QVERIFY(board->sessions(true).isEmpty());
}

void OldSessionsTest::refusesALateEvent()
{
    Script s(u"s1"_s);
    TestBoard board;
    const Event first = s.turn(kNoon);
    board->apply({first, s.end(kNoon + 1h)});
    cleanUp(board, kNoon + kYear + 2h);
    QVERIFY(!isThere(board, s));
    for (int opened = 0; opened < 2; ++opened) {
        QVERIFY(board->apply({first, s.tool(kNoon + 30min)}).isEmpty()); // accepted, for nothing
        QVERIFY(board->sessions(true).isEmpty());
        QVERIFY(board.store().sessions().isEmpty());
        board.reopen();
    }
}

void OldSessionsTest::startsAnewWhenResumed()
{
    Script s(u"s1"_s);
    TestBoard board;
    Event titled = s.turn(kNoon);
    titled.title = u"Add a cart"_s;
    titled.titleSource = TitleSource::Prompt;
    board->apply({titled, s.end(kNoon + 1h)});
    const Category work = board->addCategory(u"Work"_s, {});
    board->setSessionCategory(s.key(), work.id);
    cleanUp(board, kNoon + kYear + 2h);
    QVERIFY(!isThere(board, s));

    const Time resumed = kNoon + kYear + 3h;
    board.setTime(resumed);
    board->apply({s.start(resumed, u"resume"_s), s.turn(resumed)});
    for (int opened = 0; opened < 2; ++opened) {
        const Session session = board->session(s.key());
        QVERIFY(!session.archived);
        QVERIFY(session.startedAt == resumed);
        QCOMPARE(session.state, SessionState::Working);
        QCOMPARE(session.project, u"example/shop"_s);
        QVERIFY(session.title.isEmpty());
        QCOMPARE(session.category, SessionCategory());
        board.reopen();
    }
}

// The collector may have been without its primary since the mark was made.
void OldSessionsTest::waitsForAMarkToBeSent()
{
    Script s(u"s1"_s);
    Script sent(u"s2"_s);
    TestBoard board;
    board->apply({s.turn(kNoon), sent.turn(kNoon)});
    const Category work = board->addCategory(u"Work"_s, {});
    cleanUp(board, kNoon + kYear - 1h);
    board->setSessionCategory(sent.key(), work.id);
    board->acknowledgeMarks(board->pendingMarks(kLaptop), {});
    board->setSessionCategory(s.key(), work.id);
    cleanUp(board, kNoon + kYear);
    QVERIFY(!isThere(board, sent));
    QVERIFY(isThere(board, s));
    QCOMPARE(board->pendingMarks(kLaptop).size(), 1);
    cleanUp(board, kNoon + kYear + Board::kMarkWait);
    QVERIFY(!isThere(board, s));
    QVERIFY(board->pendingMarks(kLaptop).isEmpty());
}

// A primary that has deleted it, and a secondary that has it for longer.
void OldSessionsTest::answersThePrimaryDoesNotKnowIt()
{
    Rules noLimit;
    noLimit.keepSessions = 0ms;
    Script s(u"s1"_s);
    TestBoard primary;
    TestBoard secondary(noLimit);
    const QList<Event> events{s.turn(kNoon), s.end(kNoon + 1min)};
    primary->apply(events);
    secondary->apply(events);
    const Time later = kNoon + kYear + 1h;
    cleanUp(primary, later);
    cleanUp(secondary, later);
    QVERIFY(!isThere(primary, s));
    QVERIFY(primary->marksAfter(0, kLaptop).marks.isEmpty());

    secondary->setArchived(s.key(), false);
    const QList<SessionMark> made = secondary->pendingMarks(kLaptop);
    QCOMPARE(made.size(), 2); // that it is back, and that I have seen it
    const QStringList unknown = primary->takeSecondaryMarks(made, kLaptop);
    QCOMPARE(unknown, QStringList{s.key()});
    QVERIFY(!isThere(primary, s));
    secondary->acknowledgeMarks(made, unknown);
    QCOMPARE(secondary->pendingMarks(kLaptop), made);
    // The look goes once more all the same (docs/protocol.md, "Marks").
    secondary.setTime(later + Board::kMarkWait + 1h);
    QCOMPARE(secondary->pendingMarks(kLaptop), made.last(1));
    secondary->acknowledgeMarks(made.last(1), unknown);
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
    QVERIFY(isThere(secondary, s));
}

void OldSessionsTest::ignoresAMarkOfThePrimary()
{
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.turn(kNoon)});
    cleanUp(board, kNoon + kYear);
    QVERIFY(!isThere(board, s));
    board->takePrimaryMarks(
        {{s.key(), SessionMark::Kind::Archived, false, std::nullopt, kNoon + kYear}}, 7, kLaptop);
    QCOMPARE(board->marksFetched(), 7);
    QVERIFY(board->sessions(true).isEmpty());
    QVERIFY(board.store().sessions().isEmpty());
}

// They reach back as far as the log, which had nothing of the session any more.
void OldSessionsTest::leavesTheHoursAsTheyAre()
{
    Script s(u"s1"_s);
    Script recent(u"s2"_s);
    TestBoard board;
    board->apply({s.turn(kNoon), s.ask(kNoon + 1min, u"Which one?"_s)});
    const Time last = kNoon + kYear - 2h;
    cleanUp(board, last);
    board->apply({recent.turn(last), recent.turnEnd(last + 30min)});
    board.setTime(kNoon + kYear);
    const auto hours = [&board] { return board->hours({}).toJson(); };
    const QJsonObject before = hours();
    const QJsonObject times = board->history(recent.key(), {}, 100).toJson();
    QVERIFY(isThere(board, s));
    cleanUp(board, kNoon + kYear + 1min);
    QVERIFY(!isThere(board, s));
    board.setTime(kNoon + kYear);
    QCOMPARE(hours()["hours"_L1], before["hours"_L1]);
    QCOMPARE(board->history(recent.key(), {}, 100).toJson()["days"_L1], times["days"_L1]);
}

QTEST_GUILESS_MAIN(OldSessionsTest)
#include "tst_oldsessions.moc"
