#include "TestBoard.h"

#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

using Kind = SessionMark::Kind;

SessionMark archive(const Script &s, bool archived, Time at)
{
    return {s.key(), Kind::Archived, archived, std::nullopt, at};
}

SessionMark category(const Script &s, std::optional<qint64> id, Time at)
{
    return {s.key(), Kind::Category, false, id, at};
}

// An event of the machine "desk" in place of "laptop".
Event onDesk(Event event)
{
    event.machine = u"desk"_s;
    return event;
}

const QString kLaptop = u"laptop"_s;

} // namespace

// The marks made by hand, between a primary and its secondary (docs/one-app.md, "Sessions'
// marks").
class MarksTest : public QObject
{
    Q_OBJECT

private slots:
    void recordsWhatIsDoneByHand();
    void neverSendsWhatTheClocksArchive();
    void takesTheLatestFromASecondary();
    void takesTheLatestFromThePrimary();
    void takesATieAfterItWasSent();
    void doesWhatAMarkDidAtItsTime();
    void takesOnlyTheMachinesOwn();
    void keepsOtherComputersOfTheSameName();
    void answersTheSessionsItDoesNotKnow();
    void skipsACategoryThatIsGone();
    void waitsThirtyDaysAtMost();
    void sendsAgainWhatChangedMeanwhile();
};

void MarksTest::recordsWhatIsDoneByHand()
{
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.turn(kNoon)});
    const Category work = board->addCategory(u"Work"_s, {});
    QVERIFY(board->marksAfter(0, kLaptop).marks.isEmpty());

    board.setTime(kNoon + 1min);
    board->setArchived(s.key(), true);
    board.setTime(kNoon + 2min);
    board->setSessionCategory(s.key(), work.id);
    const QList<SessionMark> made{archive(s, true, kNoon + 1min),
                                  category(s, work.id, kNoon + 2min)};
    for (int opened = 0; opened < 2; ++opened) {
        const Board::MarksPage page = board->marksAfter(0, kLaptop);
        QCOMPARE(page.marks, made);
        QCOMPARE(page.newest, 2);
        QVERIFY(board->marksAfter(page.newest, kLaptop).marks.isEmpty());
        QCOMPARE(board->pendingMarks(kLaptop), made);
        board.reopen();
    }

    // Back to the project's default, which is a mark too.
    board.setTime(kNoon + 3min);
    board->setSessionCategory(s.key(), std::nullopt);
    const Board::MarksPage page = board->marksAfter(2, kLaptop);
    QCOMPARE(page.newest, 3);
    QCOMPARE(page.marks, (QList{made.first(), category(s, std::nullopt, kNoon + 3min)}));
}

void MarksTest::neverSendsWhatTheClocksArchive()
{
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.turn(kNoon), s.end(kNoon + 1min)});
    board.setTime(kNoon + 2h);
    board->tick();
    QVERIFY(board->session(s.key()).archived);
    // New events bring it back: no mark either.
    board->apply({s.start(kNoon + 2h)});
    QVERIFY(!board->session(s.key()).archived);
    QVERIFY(board->marksAfter(0, kLaptop).marks.isEmpty());
    QVERIFY(board->pendingMarks(kLaptop).isEmpty());
    QCOMPARE(board->marksAfter(0, kLaptop).newest, 0);
}

// On the primary, a tie keeps its own.
void MarksTest::takesTheLatestFromASecondary()
{
    Script s(u"s1"_s);
    TestBoard primary;
    primary->apply({s.turn(kNoon)});
    const Category work = primary->addCategory(u"Work"_s, {});
    primary.setTime(kNoon + 10min);
    primary->setArchived(s.key(), true);
    primary->setSessionCategory(s.key(), work.id);

    // Older, and as old: nothing changes, and its own go to the secondary again.
    QVERIFY(
        primary
            ->takeSecondaryMarks({archive(s, false, kNoon + 5min), archive(s, false, kNoon + 10min),
                                  category(s, 0, kNoon + 10min)},
                                 kLaptop)
            .isEmpty());
    QVERIFY(primary->session(s.key()).archived);
    QCOMPARE(primary->session(s.key()).category.id, work.id);
    QCOMPARE(primary->marksAfter(2, kLaptop).marks,
             (QList{archive(s, true, kNoon + 10min), category(s, work.id, kNoon + 10min)}));
    QCOMPARE(primary->marksAfter(0, kLaptop).newest, 3);
    // Not again for the same ones as its own.
    primary->takeSecondaryMarks({archive(s, true, kNoon + 5min), category(s, work.id, kNoon)},
                                kLaptop);
    QCOMPARE(primary->marksAfter(0, kLaptop).newest, 3);

    // Later, each kind for itself.
    primary->takeSecondaryMarks({archive(s, false, kNoon + 5min), category(s, 0, kNoon + 11min)},
                                kLaptop);
    QVERIFY(primary->session(s.key()).archived);
    QCOMPARE(primary->session(s.key()).category.id, 0);
    QCOMPARE(primary->session(s.key()).category.source, SessionCategory::Source::Manual);
    primary->takeSecondaryMarks({archive(s, false, kNoon + 12min)}, kLaptop);
    QVERIFY(!primary->session(s.key()).archived);

    // What it took goes to the secondary with its own time, and is none of the primary's own.
    const Board::MarksPage page = primary->marksAfter(3, kLaptop);
    QCOMPARE(page.newest, 5);
    QCOMPARE(page.marks, (QList{archive(s, false, kNoon + 12min), category(s, 0, kNoon + 11min)}));
    QVERIFY(primary->pendingMarks(kLaptop).isEmpty());
    primary.reopen();
    QCOMPARE(primary->marksAfter(3, kLaptop).marks, page.marks);
    QVERIFY(!primary->session(s.key()).archived);
}

// On a secondary, a tie goes to the primary's.
void MarksTest::takesTheLatestFromThePrimary()
{
    Script s(u"s1"_s);
    TestBoard secondary;
    secondary->apply({s.turn(kNoon)});
    const Category work = secondary->addCategory(u"Work"_s, {});
    secondary.setTime(kNoon + 10min);
    secondary->setArchived(s.key(), true);
    secondary->setSessionCategory(s.key(), work.id);

    secondary->takePrimaryMarks({archive(s, false, kNoon + 5min), category(s, 0, kNoon + 10min)}, 7,
                                kLaptop);
    QVERIFY(secondary->session(s.key()).archived);
    QCOMPARE(secondary->session(s.key()).category.id, 0);
    QCOMPARE(secondary->session(s.key()).category.source, SessionCategory::Source::Manual);
    QCOMPARE(secondary->marksFetched(), 7);
    // What it took is not sent back.
    QCOMPARE(secondary->pendingMarks(kLaptop), QList{archive(s, true, kNoon + 10min)});

    secondary->takePrimaryMarks({archive(s, false, kNoon + 10min)}, 9, kLaptop);
    QVERIFY(!secondary->session(s.key()).archived);
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
    secondary.reopen();
    QCOMPARE(secondary->marksFetched(), 9);
    QVERIFY(!secondary->session(s.key()).archived);
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
}

// The primary took the secondary's mark, and then gave one of its own at the same time: the
// secondary takes that one too, though only the category differs from what it has.
void MarksTest::takesATieAfterItWasSent()
{
    Script s(u"s1"_s);
    TestBoard secondary;
    secondary->apply({s.turn(kNoon)});
    const Category work = secondary->addCategory(u"Work"_s, {});
    const Category home = secondary->addCategory(u"Home"_s, {});
    secondary.setTime(kNoon + 10min);
    secondary->setSessionCategory(s.key(), work.id);
    secondary->acknowledgeMarks(secondary->pendingMarks(kLaptop), {});
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());

    secondary->takePrimaryMarks({category(s, home.id, kNoon + 10min)}, 3, kLaptop);
    QCOMPARE(secondary->session(s.key()).category.id, home.id);
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
    secondary.reopen();
    QCOMPARE(secondary->session(s.key()).category.id, home.id);
}

void MarksTest::doesWhatAMarkDidAtItsTime()
{
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.turn(kNoon), s.end(kNoon + 1min)});
    board.setTime(kNoon + 2h);
    board->tick();
    QVERIFY(board->session(s.key()).archived);

    // Brought back an hour ago, so the clock that archives an ended session an hour after it is
    // due again.
    board->takeSecondaryMarks({archive(s, false, kNoon + 1h)}, kLaptop);
    QVERIFY(!board->session(s.key()).archived);
    board.setTime(kNoon + 2h + 1s);
    board->tick();
    QVERIFY(board->session(s.key()).archived);

    // Archived before an event that came since: that event brought it back.
    board.setTime(kNoon + 3h);
    board->apply({s.start(kNoon + 3h)});
    QVERIFY(!board->session(s.key()).archived);
    board->takeSecondaryMarks({archive(s, true, kNoon + 2h + 30min)}, kLaptop);
    QVERIFY(!board->session(s.key()).archived);
    QCOMPARE(board->marksAfter(0, kLaptop).marks, QList{archive(s, true, kNoon + 2h + 30min)});
    board->takeSecondaryMarks({archive(s, true, kNoon + 3h)}, kLaptop);
    QVERIFY(board->session(s.key()).archived);
}

void MarksTest::takesOnlyTheMachinesOwn()
{
    Script laptop(u"s1"_s);
    Script desk(u"s2"_s);
    TestBoard board;
    board->apply({laptop.turn(kNoon), onDesk(desk.turn(kNoon))});
    board.setTime(kNoon + 1min);
    board->setArchived(laptop.key(), true);
    board->setArchived(desk.key(), true);

    QCOMPARE(board->marksAfter(0, u"desk"_s).marks, QList{archive(desk, true, kNoon + 1min)});
    QCOMPARE(board->pendingMarks(u"desk"_s), QList{archive(desk, true, kNoon + 1min)});
    QVERIFY(board->marksAfter(0, u"nobody"_s).marks.isEmpty());
    QVERIFY(board->marksAfter(0, {}).marks.isEmpty());

    // The desk's secondary cannot change the laptop's sessions, nor does it wait for them.
    QVERIFY(board
                ->takeSecondaryMarks(
                    {archive(laptop, false, kNoon + 2min), archive(desk, false, kNoon + 2min)},
                    u"desk"_s)
                .isEmpty());
    QVERIFY(board->session(laptop.key()).archived);
    QVERIFY(!board->session(desk.key()).archived);
    board->takePrimaryMarks({archive(laptop, false, kNoon + 2min)}, 1, u"desk"_s);
    QVERIFY(board->session(laptop.key()).archived);
}

// docs/one-app.md, "A secondary for other computers": on a secondary that takes other computers,
// one of them can have the name of the secondary's own. Its sessions came with its token, and their
// marks are never sent, nor taken.
void MarksTest::keepsOtherComputersOfTheSameName()
{
    Script own(u"s1"_s);
    Script other(u"s2"_s);
    TestBoard secondary;
    secondary->apply({own.turn(kNoon)});
    const EventSender elsewhere{.machine = 2, .name = kLaptop, .isOtherComputer = true};
    secondary->apply({other.turn(kNoon)}, elsewhere);
    // Its own computer cannot take a session back from another one.
    secondary->apply({other.turn(kNoon + 1s), own.turn(kNoon + 1s)});
    secondary.setTime(kNoon + 1min);
    secondary->setArchived(own.key(), true);
    secondary->setArchived(other.key(), true);

    QCOMPARE(secondary->pendingMarks(kLaptop), QList{archive(own, true, kNoon + 1min)});
    secondary.reopen();
    QCOMPARE(secondary->pendingMarks(kLaptop), QList{archive(own, true, kNoon + 1min)});
    secondary->takePrimaryMarks(
        {archive(own, false, kNoon + 2min), archive(other, false, kNoon + 2min)}, 1, kLaptop);
    QVERIFY(!secondary->session(own.key()).archived);
    QVERIFY(secondary->session(other.key()).archived);
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());

    // An event of another computer for a session that was the own computer's: neither then.
    secondary.setTime(kNoon + 4min);
    secondary->apply({own.turn(kNoon + 3min)}, elsewhere);
    secondary->setArchived(own.key(), true);
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
    secondary.reopen();
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
}

void MarksTest::answersTheSessionsItDoesNotKnow()
{
    Script s(u"s1"_s);
    Script missing(u"s2"_s);
    TestBoard board;
    board->apply({s.turn(kNoon)});
    QCOMPARE(board->takeSecondaryMarks({archive(missing, true, kNoon), archive(s, true, kNoon),
                                        category(missing, 0, kNoon)},
                                       kLaptop),
             QStringList{missing.key()});
    QVERIFY(board->session(s.key()).archived);
    // When its events have come, it is known.
    board->apply({missing.turn(kNoon - 1min)});
    QVERIFY(board->takeSecondaryMarks({archive(missing, true, kNoon)}, kLaptop).isEmpty());
    QVERIFY(board->session(missing.key()).archived);
}

void MarksTest::skipsACategoryThatIsGone()
{
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.turn(kNoon)});
    const Category work = board->addCategory(u"Work"_s, {});
    board->deleteCategory(work.id);
    board->takeSecondaryMarks({category(s, work.id, kNoon), archive(s, true, kNoon)}, kLaptop);
    QCOMPARE(board->session(s.key()).category.source, SessionCategory::Source::None);
    QVERIFY(board->session(s.key()).archived);
    QCOMPARE(board->marksAfter(0, kLaptop).marks, QList{archive(s, true, kNoon)});
}

void MarksTest::waitsThirtyDaysAtMost()
{
    Script s(u"s1"_s);
    Script later(u"s2"_s);
    TestBoard secondary;
    secondary->apply({s.turn(kNoon), later.turn(kNoon)});
    secondary->setArchived(s.key(), true);
    const QList<SessionMark> sent = secondary->pendingMarks(kLaptop);
    QCOMPARE(sent, QList{archive(s, true, kNoon)});

    // The primary does not know the session yet: sent again.
    secondary->acknowledgeMarks(sent, {s.key()});
    QCOMPARE(secondary->pendingMarks(kLaptop), sent);
    secondary.setTime(kNoon + Board::kMarkWait);
    QCOMPARE(secondary->pendingMarks(kLaptop), sent);

    // Then no more, also after a restart.
    secondary->setArchived(later.key(), true);
    secondary.setTime(kNoon + Board::kMarkWait + 1ms);
    QCOMPARE(secondary->pendingMarks(kLaptop),
             QList{archive(later, true, kNoon + Board::kMarkWait)});
    secondary.reopen();
    QCOMPARE(secondary->pendingMarks(kLaptop),
             QList{archive(later, true, kNoon + Board::kMarkWait)});
    // An answer that comes too late gives up on it too.
    secondary.setTime(kNoon + 2 * Board::kMarkWait + 1ms);
    secondary->acknowledgeMarks({archive(later, true, kNoon + Board::kMarkWait)}, {later.key()});
    secondary.reopen();
    secondary.setTime(kNoon);
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
}

void MarksTest::sendsAgainWhatChangedMeanwhile()
{
    Script s(u"s1"_s);
    TestBoard secondary;
    secondary->apply({s.turn(kNoon)});
    secondary->setArchived(s.key(), true);
    secondary->setSessionCategory(s.key(), 0);
    const QList<SessionMark> sent = secondary->pendingMarks(kLaptop);
    QCOMPARE(sent.size(), 2);
    secondary.setTime(kNoon + 1s);
    secondary->setArchived(s.key(), false);
    secondary->acknowledgeMarks(sent, {});
    // Who brings it back has seen it, which is a mark too (tst_seenmarks).
    SessionMark look{s.key(), Kind::Seen, false, std::nullopt, kNoon + 1s};
    look.seenUntil = kNoon;
    QCOMPARE(secondary->pendingMarks(kLaptop), (QList{archive(s, false, kNoon + 1s), look}));
    secondary->acknowledgeMarks(secondary->pendingMarks(kLaptop), {});
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
}

QTEST_GUILESS_MAIN(MarksTest)
#include "tst_marks.moc"
