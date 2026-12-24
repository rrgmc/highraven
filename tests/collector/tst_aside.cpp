#include "TestBoard.h"

#include <QSignalSpy>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

using Kind = SessionStatus::Kind;

namespace
{

Kind statusOf(TestBoard &board, const Script &script)
{
    return board->session(script.key()).status.kind;
}

void setAside(TestBoard &board, const Script &script)
{
    board->setAside(script.key(), board->session(script.key()).wait);
}

void tickAt(TestBoard &board, Time time)
{
    board.setTime(time);
    board->tick();
}

} // namespace

// What needs me, and I see to later (docs/collector.md, "Set aside").
class AsideTest : public QObject
{
    Q_OBJECT

private slots:
    void noLongerNeedsMe();
    void aNewQuestionCountsAgain();
    void aSecondQuestionInTheSameStateCountsAgain();
    void aQuestionThatIGotNotToSeeIsRefused();
    void whatDoesNotNeedMeHasNoWait();
    void anErrorAndASilenceToo();
    void staysAfterARestart();
    void aLateEventLeavesIt();
    void outlivesTheLog();
    void handlesItsNotices();
    void isNotToldLater();
    void archivingLeavesIt();
};

void AsideTest::noLongerNeedsMe()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon + 10s, u"May I?"_s)});
    QVERIFY(dependsOnMe(board->session(s.key())));
    QCOMPARE(board->waitingSessions().needInput, QStringList{s.key()});
    const QSignalSpy changed(&*board, &Board::sessionsChanged);
    const QSignalSpy marks(&*board, &Board::markMade);
    setAside(board, s);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(marks.count(), 0); // a secondary's marks are others

    const Session session = board->session(s.key());
    QVERIFY(session.isSetAside() && !dependsOnMe(session));
    // The question stays there to answer.
    QCOMPARE(session.state, SessionState::NeedsInput);
    QCOMPARE(session.needs->message, u"May I?"_s);
    QVERIFY(!session.wait.isEmpty());
    QCOMPARE(board->sessions(false).size(), 1);
    QCOMPARE(board->waitingSessions(), Board::WaitingSessions());

    setAside(board, s); // again changes nothing
    QCOMPARE(changed.count(), 1);
    board->setAside(s.key(), {});
    QCOMPARE(statusOf(board, s), Kind::NeedsYou);
    QCOMPARE(board->waitingSessions().needInput, QStringList{s.key()});
    QVERIFY_THROWS_EXCEPTION(RequestError, board->setAside(u"claude:none"_s, {}));
}

void AsideTest::aNewQuestionCountsAgain()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon + 10s, u"May I?"_s)});
    setAside(board, s);
    // What says nothing about the wait leaves it.
    board->apply({s.summary(kNoon + 20s, u"Did a thing"_s)});
    QCOMPARE(statusOf(board, s), Kind::SetAside);
    board->apply({s.tool(kNoon + 30s)});
    QCOMPARE(statusOf(board, s), Kind::Working);
    // The same words again, after it went on, are a new question.
    board->apply({s.ask(kNoon + 40s, u"May I?"_s)});
    QCOMPARE(statusOf(board, s), Kind::NeedsYou);
}

// Two subagents ask, one after the other, and nothing comes between.
void AsideTest::aSecondQuestionInTheSameStateCountsAgain()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon + 10s, u"May I?"_s, u"a1"_s)});
    setAside(board, s);
    board->apply({s.ask(kNoon + 11s, u"May I?"_s, u"a1"_s)}); // only says it again
    QCOMPARE(statusOf(board, s), Kind::SetAside);
    board->apply({s.ask(kNoon + 12s, u"And I?"_s, u"a2"_s)});
    QCOMPARE(statusOf(board, s), Kind::NeedsYou);
}

void AsideTest::aQuestionThatIGotNotToSeeIsRefused()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon + 10s, u"May I?"_s)});
    const QString seen = board->session(s.key()).wait;
    board->apply({s.tool(kNoon + 11s), s.ask(kNoon + 12s, u"And this?"_s)});
    try {
        board->setAside(s.key(), seen);
        QFAIL("it was taken");
    } catch (const RequestError &error) {
        QCOMPARE(error.kind(), RequestError::Kind::Conflict);
    }
    QCOMPARE(statusOf(board, s), Kind::NeedsYou);
}

void AsideTest::whatDoesNotNeedMeHasNoWait()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    QCOMPARE(board->session(s.key()).wait, QString());
    board->apply({s.turnEnd(kNoon + 1s)});
    QCOMPARE(board->session(s.key()).wait, QString());
    // One that goes on without the answer needs me only once its work is over, and then for the
    // question that it asked before.
    Event asks = s.questionMeanwhile(kNoon + 2s, u"Later?"_s);
    asks.background = true;
    board->apply({asks});
    QCOMPARE(board->session(s.key()).wait, QString());
    board.setTime(kNoon + 1h);
    QCOMPARE(board->session(s.key()).state, SessionState::NeedsInput);
    QCOMPARE(board->session(s.key()).wait, asks.id);
    // Stale, its silence is old news, and its question still waits.
    Script silent(u"s2"_s);
    board->apply({silent.turn(kNoon)});
    QVERIFY(!board->session(silent.key()).wait.isEmpty());
    board.setTime(kNoon + 13h);
    QCOMPARE(board->session(silent.key()).wait, QString());
    QCOMPARE(board->session(s.key()).wait, asks.id);
}

void AsideTest::anErrorAndASilenceToo()
{
    TestBoard board;
    Script failed(u"s1"_s), stuck(u"s2"_s);
    board->apply(
        {failed.turn(kNoon), failed.event(EventType::TurnError, kNoon + 1s), stuck.turn(kNoon)});
    setAside(board, failed);
    QCOMPARE(statusOf(board, failed), Kind::SetAside);

    board.setTime(kNoon + 21min);
    QVERIFY(board->session(stuck.key()).stuck);
    setAside(board, stuck);
    QCOMPARE(statusOf(board, stuck), Kind::SetAside);
    QVERIFY(!dependsOnMe(board->session(stuck.key())));
    // It moves again. The next silence is another one.
    board->apply({stuck.tool(kNoon + 21min)});
    QCOMPARE(statusOf(board, stuck), Kind::Working);
    board.setTime(kNoon + 42min);
    QVERIFY(dependsOnMe(board->session(stuck.key())));
}

void AsideTest::staysAfterARestart()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon + 10s, u"May I?"_s)});
    setAside(board, s);
    board.reopen();
    QCOMPARE(statusOf(board, s), Kind::SetAside);
    board->setAside(s.key(), {});
    board.reopen();
    QCOMPARE(statusOf(board, s), Kind::NeedsYou);
}

// It shows that the wait began earlier than it seemed, or changes nothing of it.
void AsideTest::aLateEventLeavesIt()
{
    TestBoard board;
    Script s(u"s1"_s);
    const Event turn = s.turn(kNoon);
    const Event tool = s.tool(kNoon + 5s);
    board->apply({turn, s.ask(kNoon + 10s, u"May I?"_s)});
    setAside(board, s);
    board->apply({tool});
    QCOMPARE(statusOf(board, s), Kind::SetAside);
}

// The events go after 35 days, and what they made of the session stays in its base.
void AsideTest::outlivesTheLog()
{
    Rules rules;
    rules.stale = rules.archiveIdle = 0ms;
    TestBoard board(rules);
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon + 10s, u"May I?"_s, u"a1"_s),
                  s.ask(kNoon + 11s, u"And I?"_s, u"a2"_s)});
    setAside(board, s);
    board.setTime(kNoon + 24h * 40);
    while (board->prune()) {
    }
    QCOMPARE(board.store().eventCount(), 0);
    board.reopen();
    QCOMPARE(statusOf(board, s), Kind::SetAside);
}

void AsideTest::handlesItsNotices()
{
    TestBoard board;
    Script s(u"s1"_s), other(u"s2"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s), other.turn(kNoon),
                  other.ask(kNoon, u"And I?"_s)});
    tickAt(board, kNoon + 1min);
    QCOMPARE(board->noticesAfter(0).size(), 2);
    QSignalSpy handled(&*board, &Board::noticesHandled);
    setAside(board, s);
    QCOMPARE(handled.count(), 1);
    QCOMPARE(board->noticesAfter(0).size(), 1);
    QCOMPARE(board->noticesAfter(0).first().sessionId, other.key());
    // Taking it back brings no notice.
    board->setAside(s.key(), {});
    tickAt(board, kNoon + 10min);
    QCOMPARE(board->noticesAfter(0).size(), 1);
    // Its next question does.
    board->apply({s.tool(kNoon + 11min), s.ask(kNoon + 12min, u"And now?"_s)});
    tickAt(board, kNoon + 13min);
    QCOMPARE(board->noticesAfter(0).size(), 2);
}

void AsideTest::isNotToldLater()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    board.setTime(kNoon + 5s); // before its notice is due
    setAside(board, s);
    tickAt(board, kNoon + 5min);
    QCOMPARE(board->noticesAfter(0).size(), 0);
}

void AsideTest::archivingLeavesIt()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    setAside(board, s);
    board->setArchived(s.key(), true);
    board->setArchived(s.key(), false);
    QCOMPARE(statusOf(board, s), Kind::SetAside);
}

QTEST_GUILESS_MAIN(AsideTest)
#include "tst_aside.moc"
