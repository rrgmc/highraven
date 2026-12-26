#include "TestBoard.h"

#include "protocol/NoticeText.h"

#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

NoticeRules everyKind()
{
    NoticeRules rules;
    rules.error = rules.stuck = true;
    return rules;
}

QStringList kinds(TestBoard &board)
{
    QStringList kinds;
    for (const Notice &notice : board.store().noticesAfter(0, kNoTime))
        kinds.append(notice.kind);
    return kinds;
}

qsizetype told(TestBoard &board)
{
    return kinds(board).size();
}

void tickAt(TestBoard &board, Time time)
{
    board.setTime(time);
    board->tick();
}

} // namespace

// What the collector tells me, and when (docs/collector.md, "Notifications").
class NoticesTest : public QObject
{
    Q_OBJECT

private slots:
    void tellsOfAWaitOnce();
    void saysThatAPlanWaits();
    void aQuestionThatCanWaitIsToldLater();
    void leavesAQuickAnswerAlone();
    void countsFromTheFirstEventOfTheWait();
    void comingBackIsANewWait();
    void aReportAsksNothingAnew_data();
    void aReportAsksNothingAnew();
    void aReportRepeatsNoQuestionThatCanWait();
    void lateEventsThatAreOverStayQuiet_data();
    void lateEventsThatAreOverStayQuiet();
    void aLateWaitThatIsStillOpenIsToldAtOnce();
    void aLateEventMakesNoSecondWait();
    void neverForWhatIsOutOfSight();
    void aRestartRepeatsNothing();
    void aNewKindStartsWithWhatComes();
    void rulesChangeWhileItRuns();
    void tellsOfAGuessLater();
    void leavesAGuessThatWasWrongAlone();
    void aGuessCanStayQuiet();
    void tellsWhatIsAnnouncedAfterAGuess();
    void anErrorSaysWhy();
    void stuckOncePerSpell();
    void finishingATurnIsQuiet();
    void showsInTheFeed();
    void ticksOftenEnough();
    void saysWhetherToAsk();
    void readsItsSettings();
    void refusesWrongSettings_data();
    void refusesWrongSettings();
    void writesTheSimpleStyle();
    void leadsWithTheProject();
};

void NoticesTest::tellsOfAWaitOnce()
{
    TestBoard board;
    const QSignalSpy added(&*board, &Board::noticeAdded);
    Script s(u"s1"_s);
    const Event question = s.question(kNoon + 10s, u"Should I merge it?"_s);
    board->apply({s.turn(kNoon), question});
    tickAt(board, kNoon + 14s);
    QCOMPARE(told(board), 0);
    QVERIFY(board->untilNextWait() == 1s); // no tick has to be that quick for it
    tickAt(board, kNoon + 15s);
    QVERIFY(!board->untilNextWait());
    QCOMPARE(added.count(), 1);
    const QList<Notice> notices = board->noticesAfter(0);
    QCOMPARE(notices.size(), 1);
    const Notice &notice = notices.first();
    QCOMPARE(notice.kind, u"needs_input"_s);
    QCOMPARE(notice.sessionId, s.key());
    QCOMPARE(notice.project, u"example/shop"_s);
    QCOMPARE(notice.machine, u"laptop"_s);
    QCOMPARE(notice.question, u"Should I merge it?"_s);
    QCOMPARE(notice.waitEventId, question.id);
    QVERIFY(notice.time == kNoon + 15s);
    tickAt(board, kNoon + 5h);
    QCOMPARE(told(board), 1);
}

void NoticesTest::saysThatAPlanWaits()
{
    TestBoard board;
    Script s(u"s1"_s);
    Event plan = s.event(EventType::InputRequired, kNoon + 10s);
    plan.needs = Needs{QString::fromLatin1(kReasonPlan), {}, u"ExitPlanMode"_s, {}};
    // The agent's own plain notice about the same wait.
    Event plain = s.event(EventType::InputRequired, kNoon + 16s);
    plain.needs = Needs{u"approval"_s, {}, {}, {}};
    board->apply({s.turn(kNoon), plan, plain});
    tickAt(board, kNoon + 70s);
    const QList<Notice> notices = board->noticesAfter(0);
    QCOMPARE(notices.size(), 1);
    QCOMPARE(notices.first().question, QString());
    QCOMPARE(noticeBody(notices.first()), u"Plan to approve (example/shop, laptop)"_s);
    QCOMPARE(noticeBody(Notice::fromJson(notices.first().toJson())), noticeBody(notices.first()));
    // And in the feed, which is all that the Notifications panel has.
    const QList<Activity> entries = board->activity({}, 100).entries;
    const auto told = std::ranges::find(entries, ActivityKind::Notice, &Activity::kind);
    QVERIFY(told != entries.end());
    QCOMPARE(askedText(told->reason, told->question), u"Plan to approve"_s);
}

void NoticesTest::aQuestionThatCanWaitIsToldLater()
{
    TestBoard board;
    Script s(u"s1"_s);
    const Event question = s.questionMeanwhile(kNoon + 10s, u"Should I merge it?"_s);
    board->apply(
        {s.turn(kNoon), s.subagent(EventType::SubagentStart, kNoon + 5s, u"a1"_s), question});
    tickAt(board, kNoon + 10min);
    QCOMPARE(told(board), 0);
    board->apply({s.subagent(EventType::SubagentEnd, kNoon + 10min, u"a1"_s)});
    tickAt(board, kNoon + 10min + 59s);
    QCOMPARE(told(board), 0);
    QVERIFY(board->untilNextWait() == 1s);
    tickAt(board, kNoon + 11min);
    const QList<Notice> notices = board->noticesAfter(0);
    QCOMPARE(notices.size(), 1);
    QCOMPARE(notices.first().kind, u"needs_input"_s);
    QCOMPARE(notices.first().question, u"Should I merge it?"_s);
    QCOMPARE(notices.first().waitEventId, question.id);
}

void NoticesTest::leavesAQuickAnswerAlone()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon + 1s, u"May I?"_s)});
    tickAt(board, kNoon + 5s);
    board->apply({s.tool(kNoon + 5s)});
    tickAt(board, kNoon + 10min);
    QCOMPARE(told(board), 0);
}

void NoticesTest::countsFromTheFirstEventOfTheWait()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon + 1s, u"May I?"_s)});
    // The same wait, said again.
    board.setTime(kNoon + 10s);
    board->apply({s.ask(kNoon + 10s, u"May I?"_s)});
    tickAt(board, kNoon + 16s);
    QCOMPARE(told(board), 1);
}

void NoticesTest::comingBackIsANewWait()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    tickAt(board, kNoon + 1min);
    // The same question after an answer.
    board.setTime(kNoon + 2min + 14s);
    board->apply({s.tool(kNoon + 2min), s.ask(kNoon + 2min + 10s, u"May I?"_s)});
    board->tick();
    QCOMPARE(told(board), 1);
    tickAt(board, kNoon + 2min + 15s);
    QCOMPARE(told(board), 2);
    const QList<Notice> notices = board->noticesAfter(0);
    QVERIFY(notices.at(0).waitEventId != notices.at(1).waitEventId);
}

void NoticesTest::aReportAsksNothingAnew_data()
{
    QTest::addColumn<QString>("second"); // what the turn ends with, or nothing
    QTest::addColumn<bool>("isReport");
    QTest::addColumn<int>("expected");
    QTest::newRow("the same") << u"Which one?"_s << true << 1;
    QTest::newRow("another one") << u"When?"_s << true << 2;
    QTest::newRow("none") << QString() << true << 1;
    QTest::newRow("the same after a prompt") << u"Which one?"_s << false << 2;
}

void NoticesTest::aReportAsksNothingAnew()
{
    QFETCH(QString, second);
    QFETCH(bool, isReport);
    QFETCH(int, expected);
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.question(kNoon + 1min, u"Which one?"_s)});
    tickAt(board, kNoon + 10min);
    QCOMPARE(told(board), 1);
    const QString wait = board->session(s.key()).wait;
    // At an interval, and the collector starts anew in the middle of each.
    for (const Time time : {kNoon + 15min, kNoon + 30min}) {
        board->apply({isReport ? s.reportTurn(time) : s.turn(time)});
        tickAt(board, time + 10s);
        QCOMPARE(board->session(s.key()).state, SessionState::Working);
        QCOMPARE(board->session(s.key()).stillAsks, isReport);
        QCOMPARE(board->waitingSessions().meanwhile.contains(s.key()), isReport);
        QCOMPARE(board->session(s.key()).unseenSince, isReport ? kNoon + 1min : kNoTime);
        board.reopen();
        board->apply({second.isEmpty() ? s.turnEnd(time + 1min)
                                       : s.question(time + 1min, second)});
        tickAt(board, time + 5min);
        QCOMPARE(told(board), expected);
        QVERIFY(!board->session(s.key()).stillAsks);
        QCOMPARE(board->session(s.key()).wait == wait, expected == 1 && !second.isEmpty());
        if (expected != 1 || second.isEmpty())
            return;
        QCOMPARE(board->session(s.key()).stateSince, kNoon + 1min);
    }
}

// It has waited for long enough already, so the report does not send it back to the background.
void NoticesTest::aReportRepeatsNoQuestionThatCanWait()
{
    const auto asks = [](Script &script, Time time) {
        Event made = script.questionMeanwhile(time, u"Which one?"_s);
        made.background = true; // such as a server
        return made;
    };
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), asks(s, kNoon + 1min)});
    // While it goes on without the answer, nothing is told yet.
    board->apply({s.reportTurn(kNoon + 5min), asks(s, kNoon + 6min)});
    tickAt(board, kNoon + 10min);
    QVERIFY(board->session(s.key()).asksMeanwhile());
    QCOMPARE(board->session(s.key()).stateSince, kNoon + 1min);
    QCOMPARE(told(board), 0);
    tickAt(board, kNoon + 40min);
    QCOMPARE(board->session(s.key()).state, SessionState::NeedsInput);
    QCOMPARE(told(board), 1);
    board->apply({s.reportTurn(kNoon + 45min), asks(s, kNoon + 46min)});
    tickAt(board, kNoon + 47min);
    QCOMPARE(board->session(s.key()).state, SessionState::NeedsInput);
    tickAt(board, kNoon + 90min);
    QCOMPARE(told(board), 1);
}

void NoticesTest::lateEventsThatAreOverStayQuiet_data()
{
    QTest::addColumn<bool>("together");
    QTest::addColumn<bool>("endFirst");
    QTest::newRow("in one batch") << true << false;
    QTest::newRow("in one batch, the other way round") << true << true;
    QTest::newRow("the end comes first") << false << true;
}

void NoticesTest::lateEventsThatAreOverStayQuiet()
{
    QFETCH(bool, together);
    QFETCH(bool, endFirst);
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    const Event wait = s.ask(kNoon + 1min, u"May I?"_s);
    const Event end = s.tool(kNoon + 30min);
    board.setTime(kNoon + 1h);
    const QList<Event> sent = endFirst ? QList{end, wait} : QList{wait, end};
    if (together) {
        board->apply(sent);
    } else {
        for (const Event &event : sent) {
            board->apply({event});
            board->tick();
        }
    }
    board->tick();
    QCOMPARE(told(board), 0);
}

void NoticesTest::aLateWaitThatIsStillOpenIsToldAtOnce()
{
    TestBoard board;
    Script s(u"s1"_s);
    board.setTime(kNoon + 1h);
    board->apply({s.turn(kNoon), s.ask(kNoon + 1min, u"May I?"_s)});
    board->tick();
    QCOMPARE(told(board), 1);
}

void NoticesTest::aLateEventMakesNoSecondWait()
{
    TestBoard board;
    Script s(u"s1"_s);
    const Event first = s.ask(kNoon + 10s, u"May I?"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon + 20s, u"May I?"_s)});
    tickAt(board, kNoon + 2min);
    QCOMPARE(told(board), 1);
    // It began earlier than it seemed, with another event.
    board->apply({first});
    tickAt(board, kNoon + 10min);
    QCOMPARE(told(board), 1);
}

void NoticesTest::neverForWhatIsOutOfSight()
{
    TestBoard board;
    // Archived by hand, and brought back by hand, by someone who then sees it.
    Script archived(u"s1"_s);
    board->apply({archived.turn(kNoon), archived.ask(kNoon, u"May I?"_s)});
    board->setArchived(archived.key(), true);
    tickAt(board, kNoon + 10min);
    QCOMPARE(told(board), 0);
    board->setArchived(archived.key(), false);
    tickAt(board, kNoon + 11min);
    QCOMPARE(told(board), 0);

    // Known only from a summary.
    board->apply({Script(u"s2"_s).summary(kNoon, u"Did a thing"_s)});
    tickAt(board, kNoon + 12min);
    QCOMPARE(told(board), 0);

    // Stale: what a queue brings after days is no news.
    Script stale(u"s3"_s);
    board.setTime(kNoon + 24h);
    board->apply({stale.turn(kNoon), stale.ask(kNoon + 1min, u"May I?"_s)});
    board->tick();
    QCOMPARE(told(board), 0);
}

void NoticesTest::aRestartRepeatsNothing()
{
    TestBoard board;
    Script s(u"s1"_s);
    Script t(u"s2"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    tickAt(board, kNoon + 1min);
    QCOMPARE(told(board), 1);
    board->apply({t.turn(kNoon + 1min), t.ask(kNoon + 1min, u"And I?"_s)});
    // What came due while it was away is told.
    board.setTime(kNoon + 30min);
    board.reopen();
    board->tick();
    QCOMPARE(told(board), 2);
    QCOMPARE(board->noticesAfter(0).last().sessionId, t.key());
    board.reopen();
    board->tick();
    QCOMPARE(told(board), 2);
}

void NoticesTest::aNewKindStartsWithWhatComes()
{
    NoticeRules off;
    off.needsInput = false;
    TestBoard board({}, QTimeZone::UTC, off);
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    tickAt(board, kNoon + 1h);
    QCOMPARE(told(board), 0);
    // As after an upgrade that knows more kinds, or a change of the config file.
    board.reopen(NoticeRules());
    board->tick();
    QCOMPARE(told(board), 0);
    board->apply({s.tool(kNoon + 1h), s.ask(kNoon + 1h, u"And now?"_s)});
    tickAt(board, kNoon + 1h + 1min);
    QCOMPARE(told(board), 1);
    // Off and on again is the same.
    board.reopen(off);
    board->apply({s.tool(kNoon + 1h + 2min), s.ask(kNoon + 1h + 2min, u"Again?"_s)});
    board.setTime(kNoon + 2h);
    board.reopen(NoticeRules());
    board->tick();
    QCOMPARE(told(board), 1);
}

// The same as a restart with another config file, without one.
void NoticesTest::rulesChangeWhileItRuns()
{
    NoticeRules off;
    off.needsInput = false;
    TestBoard board({}, QTimeZone::UTC, off);
    Script waits(u"s1"_s);
    Script works(u"s2"_s);
    board->apply({waits.turn(kNoon), waits.ask(kNoon, u"May I?"_s), works.turn(kNoon)});
    tickAt(board, kNoon + 10min);
    QVERIFY(!board->session(works.key()).stuck);
    const QSignalSpy changed(&*board, &Board::sessionsChanged);

    Rules strict;
    strict.stuck = 5min;
    NoticeRules on;
    on.after = 10s;
    board->setRules(strict, on);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(changed.first().first().value<QSet<QString>>().size(), 2);
    QVERIFY(board->session(works.key()).stuck);
    board->tick();
    QCOMPARE(told(board), 0); // it waited already
    board->apply({waits.tool(kNoon + 10min), waits.ask(kNoon + 10min, u"And now?"_s)});
    tickAt(board, kNoon + 10min + 10s);
    QCOMPARE(told(board), 1);

    // It is what a restart makes of it, too.
    board->setRules({}, on);
    QVERIFY(!board->session(works.key()).stuck);
    QCOMPARE(told(board), 1);
    board->setRules({}, on);
    QCOMPARE(changed.count(), 3); // the same again tells nobody
}

void NoticesTest::tellsOfAGuessLater()
{
    TestBoard board;
    Script s(u"s1"_s);
    const Event call = s.call(kNoon);
    board->apply({call});
    QVERIFY(board->untilNextGuess() == 20s);
    tickAt(board, kNoon + 20s);
    QVERIFY(!board->untilNextGuess());
    QVERIFY(board->session(s.key()).mayNeedInput());
    tickAt(board, kNoon + 3min + 19s);
    QCOMPARE(told(board), 0);
    tickAt(board, kNoon + 3min + 20s);
    QCOMPARE(kinds(board), QStringList{u"may_need_input"_s});
    const Notice notice = board->noticesAfter(0).first();
    QCOMPARE(notice.waitEventId, call.id);
    QCOMPARE(notice.question, QString());
    const Activity newest = board->activity({}, 1).entries.first();
    QCOMPARE(newest.kind, ActivityKind::Notice);
    QVERIFY(newest.isInferred);
    tickAt(board, kNoon + 5h);
    board.reopen();
    tickAt(board, kNoon + 6h);
    QCOMPARE(told(board), 1);
}

void NoticesTest::leavesAGuessThatWasWrongAlone()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.call(kNoon)});
    tickAt(board, kNoon + 3min);
    board->apply({s.tool(kNoon + 3min)}); // it only took long
    tickAt(board, kNoon + 10min);
    QCOMPARE(told(board), 0);
}

void NoticesTest::aGuessCanStayQuiet()
{
    Script s(u"s1"_s);
    NoticeRules off;
    off.mayNeedInput = false;
    NoticeRules noneAtAll;
    noneAtAll.needsInput = false;
    for (const NoticeRules &rules : {off, noneAtAll}) {
        TestBoard board({}, QTimeZone::UTC, rules);
        board->apply({s.call(kNoon)});
        tickAt(board, kNoon + 1h);
        QCOMPARE(told(board), 0);
    }
}

void NoticesTest::tellsWhatIsAnnouncedAfterAGuess()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.call(kNoon), s.ask(kNoon + 1min, u"May I?"_s)});
    tickAt(board, kNoon + 2min);
    QCOMPARE(kinds(board), QStringList{u"needs_input"_s});
}

void NoticesTest::anErrorSaysWhy()
{
    TestBoard board({}, QTimeZone::UTC, everyKind());
    Script s(u"s1"_s);
    Event failed = s.event(EventType::TurnError, kNoon + 1s);
    failed.failure = Failure{.reason = u"limit"_s, .limit = u"five_hours"_s, .until = kNoon + 3h};
    board->apply({s.turn(kNoon), failed});
    tickAt(board, kNoon + 2min);
    const QList<Notice> notices = board->noticesAfter(0);
    QCOMPARE(notices.size(), 1);
    QCOMPARE(notices.first().failure, failed.failure);
    QVERIFY(noticeBody(notices.first()).startsWith("5-hour limit, resets "_L1));
    const ActivityPage page = board->activity({}, 10, {}, ActivityKind::Notice);
    QCOMPARE(page.entries.size(), 1);
    QCOMPARE(page.entries.first().failure, failed.failure);
    QCOMPARE(Activity::fromJson(page.entries.first().toJson()), page.entries.first());
}

void NoticesTest::stuckOncePerSpell()
{
    TestBoard board({}, QTimeZone::UTC, everyKind());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    for (int minute = 1; minute < 60; ++minute)
        tickAt(board, kNoon + std::chrono::minutes(minute));
    QCOMPARE(kinds(board), QStringList{u"stuck"_s});
    board->apply({s.tool(kNoon + 1h)});
    tickAt(board, kNoon + 1h + 5min);
    QCOMPARE(told(board), 1);
    tickAt(board, kNoon + 2h);
    QCOMPARE(told(board), 2);
    const QList<Notice> notices = board.store().noticesAfter(0, kNoTime);
    QVERIFY(notices.at(0).waitEventId != notices.at(1).waitEventId);
}

void NoticesTest::finishingATurnIsQuiet()
{
    TestBoard board({}, QTimeZone::UTC, everyKind());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.turnEnd(kNoon + 1min)});
    tickAt(board, kNoon + 3h);
    board->apply({s.end(kNoon + 3h)});
    tickAt(board, kNoon + 3h + 5min);
    QCOMPARE(told(board), 0);
}

void NoticesTest::showsInTheFeed()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    tickAt(board, kNoon + 1min);
    board->apply({s.tool(kNoon + 2min)});
    const auto check = [&] {
        for (const ActivityPage &page :
             {board->activity({}, 100), board->history(s.key(), {}, 100).page}) {
            QList<Activity> notices = page.entries;
            notices.removeIf([](const Activity &a) { return a.kind != ActivityKind::Notice; });
            QCOMPARE(notices.size(), 1);
            QCOMPARE(notices.first().detail, u"needs_input"_s);
            QCOMPARE(notices.first().state, SessionState::NeedsInput);
            QVERIFY(notices.first().time == kNoon + 1min);
        }
    };
    check();
    board.reopen();
    check();
    tickAt(board, kNoon + 12h); // as it does all the time
    board.setTime(kNoon + std::chrono::days(36));
    while (board->prune()) {
    }
    QCOMPARE(board->activity({}, 100).entries.size(), 0);
}

void NoticesTest::ticksOftenEnough()
{
    Rules withoutGrace;
    withoutGrace.prAfterWork = 0ms;
    TestBoard board(withoutGrace);
    QVERIFY(board->tickInterval() == 3750ms);
    NoticeRules rules;
    rules.after = 10min;
    board.reopen(rules);
    QVERIFY(board->tickInterval() == 30s);
    rules.after = rules.canWaitAfter = 0ms;
    board.reopen(rules);
    QVERIFY(board->tickInterval() == 1s);
    // The end of the grace after work (M20) shows in time too.
    TestBoard graced;
    rules.after = 10min;
    graced.reopen(rules);
    QVERIFY(graced->tickInterval() == 15s);
}

// By the setting of now, not by the one that the notice was made with.
void NoticesTest::saysWhetherToAsk()
{
    NoticeRules all;
    all.computers = NoticeRules::Computers::All;
    TestBoard board;
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.time = kNoon;
    QVERIFY(board->addNotice(notice).mustClaim);
    QVERIFY(board->noticesAfter(0).first().mustClaim);
    QVERIFY(board->noticesAfter(0).first().toJson().contains("claim"_L1));
    board.reopen(all);
    QVERIFY(!board->addNotice(notice).mustClaim);
    const QList<Notice> notices = board->noticesAfter(0);
    QCOMPARE(notices.size(), 2);
    for (const Notice &known : notices) {
        QVERIFY(!known.mustClaim);
        QVERIFY(!known.toJson().contains("claim"_L1));
    }
}

void NoticesTest::readsItsSettings()
{
    QString error;
    const auto defaults = NoticeRules::fromJson(QJsonValue(QJsonValue::Undefined), error);
    QVERIFY(defaults);
    QVERIFY(defaults->isOn(u"needs_input"));
    QVERIFY(defaults->computers == NoticeRules::Computers::InUse);
    for (const QString &kind :
         {u"error"_s, u"stuck"_s, u"ci_failed"_s, u"pr_merged"_s, u"x"_s, u"turn_finished"_s})
        QVERIFY2(!defaults->isOn(kind), qPrintable(kind));
    const auto rules = NoticeRules::fromJson(
        QJsonObject{{"needs_input"_L1, false}, {"ci_failed"_L1, true}, {"after"_L1, u"90s"_s}},
        error);
    QVERIFY2(rules, qPrintable(error));
    QVERIFY(!rules->isOn(u"needs_input"));
    QVERIFY(rules->isOn(u"ci_failed"));
    QVERIFY(rules->after == 90s);
    QVERIFY(defaults->isOn(u"may_need_input"));
    QVERIFY(!rules->isOn(u"may_need_input")); // only with the other
    QVERIFY(defaults->afterFor(u"may_need_input") == 3min);
    QVERIFY(defaults->afterFor(u"needs_input") == 5s);
    QVERIFY(defaults->afterFor(u"error") == 5s);
    QVERIFY(defaults->afterFor(u"needs_input", true) == 1min);
    QVERIFY(defaults->afterFor(u"ready_to_merge") == 1min);
    QVERIFY(defaults->afterFor(u"all_merged") == 1min);
    QVERIFY(defaults->afterFor(u"pr_blocked") == 15s);
    QVERIFY(defaults->afterFor(u"turn_finished") == 15s);
    QVERIFY(defaults->afterFor(u"not_landed") == 30min);
    // What can wait never comes before what cannot.
    QVERIFY(rules->afterFor(u"needs_input", true) == 90s);
    QVERIFY(rules->afterFor(u"pr_blocked") == 90s);
    const auto patient = NoticeRules::fromJson(QJsonObject{{"can_wait_after"_L1, u"5m"_s}}, error);
    QVERIFY2(patient, qPrintable(error));
    QVERIFY(patient->afterFor(u"needs_input", true) == 5min);
    QVERIFY(patient->afterFor(u"needs_input") == 5s);
    QCOMPARE(NoticeRules::fromJson(patient->toJson(), error), patient);
    const auto later =
        NoticeRules::fromJson(QJsonObject{{"may_need_input_after"_L1, u"10m"_s}}, error);
    QVERIFY2(later, qPrintable(error));
    QVERIFY(later->afterFor(u"may_need_input") == 10min);
    QVERIFY(later->after == 5s);
    QVERIFY(defaults->phones == NoticeRules::Phones::Always);
    QVERIFY(defaults->awayAfter == 5min);
    const auto away = NoticeRules::fromJson(
        QJsonObject{{"phones"_L1, u"away"_s}, {"away_after"_L1, u"10m"_s}}, error);
    QVERIFY2(away, qPrintable(error));
    QVERIFY(away->phones == NoticeRules::Phones::Away);
    QVERIFY(away->awayAfter == 10min);
    QCOMPARE(NoticeRules::fromJson(away->toJson(), error), away);
    QJsonObject changes;
    away->writeChanges(*defaults, changes);
    QCOMPARE(changes, (QJsonObject{{"phones"_L1, "away"_L1}, {"away_after"_L1, "10m"_L1}}));
    // Every computer may show it as long as phones get it always.
    QVERIFY(NoticeRules::fromJson(
        QJsonObject{{"phones"_L1, u"always"_s}, {"computers"_L1, u"all"_s}}, error));
    for (const auto &[text, computers] : {std::pair{u"all"_s, NoticeRules::Computers::All},
                                          std::pair{u"in_use"_s, NoticeRules::Computers::InUse}}) {
        const auto read = NoticeRules::fromJson(QJsonObject{{"computers"_L1, text}}, error);
        QVERIFY2(read, qPrintable(error));
        QVERIFY(read->computers == computers);
    }
}

void NoticesTest::refusesWrongSettings_data()
{
    QTest::addColumn<QJsonValue>("json");
    QTest::addColumn<QString>("named");
    QTest::newRow("no object") << QJsonValue(true) << u"notify"_s;
    QTest::newRow("a kind that is none") << QJsonValue(QJsonObject{{"done"_L1, true}}) << u"done"_s;
    QTest::newRow("no bool") << QJsonValue(QJsonObject{{"stuck"_L1, 1}}) << u"stuck"_s;
    QTest::newRow("no time") << QJsonValue(QJsonObject{{"after"_L1, 60}}) << u"after"_s;
    QTest::newRow("no time for what can wait")
        << QJsonValue(QJsonObject{{"can_wait_after"_L1, 60}}) << u"can_wait_after"_s;
    QTest::newRow("no time for a guess")
        << QJsonValue(QJsonObject{{"may_need_input_after"_L1, false}}) << u"may_need_input_after"_s;
    QTest::newRow("no such computers")
        << QJsonValue(QJsonObject{{"computers"_L1, u"some"_s}}) << u"computers"_s;
    QTest::newRow("no text for computers")
        << QJsonValue(QJsonObject{{"computers"_L1, true}}) << u"computers"_s;
    QTest::newRow("no such phones")
        << QJsonValue(QJsonObject{{"phones"_L1, u"never"_s}}) << u"\"phones\""_s;
    QTest::newRow("no time to be away")
        << QJsonValue(QJsonObject{{"away_after"_L1, 5}}) << u"away_after"_s;
    // It says what it goes with.
    QTest::newRow("away with every computer")
        << QJsonValue(QJsonObject{{"phones"_L1, u"away"_s}, {"computers"_L1, u"all"_s}})
        << u"only with \"in_use\""_s;
}

void NoticesTest::refusesWrongSettings()
{
    QFETCH(QJsonValue, json);
    QFETCH(QString, named);
    QString error;
    QVERIFY(!NoticeRules::fromJson(json, error));
    QVERIFY2(error.contains(named), qPrintable(error));
}

void NoticesTest::writesTheSimpleStyle()
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.title = u"Fix the tray icon"_s;
    notice.project = u"example/shop"_s;
    notice.machine = u"laptop"_s;
    notice.question = u"Should I merge it?"_s;
    QCOMPARE(noticeTitle(notice), u"Needs input: Fix the tray icon"_s);
    QCOMPARE(noticeBody(notice), u"Should I merge it? (example/shop, laptop)"_s);
    notice.question.clear();
    QCOMPARE(noticeBody(notice), u"example/shop, laptop"_s);
    notice.kind = u"may_need_input"_s;
    QCOMPARE(noticeTitle(notice), u"May need input: Fix the tray icon"_s);
    notice.kind = u"turn_finished"_s;
    QCOMPARE(noticeTitle(notice), u"Turn finished: Fix the tray icon"_s);
    notice.project.clear();
    QCOMPARE(noticeBody(notice), u"laptop"_s);
    notice.kind = u"from_the_future"_s;
    QCOMPARE(noticeTitle(notice), u"Fix the tray icon"_s);
}

void NoticesTest::leadsWithTheProject()
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.title = u"Fix the tray icon"_s;
    notice.project = u"example/shop"_s;
    notice.machine = u"laptop"_s;
    notice.question = u"Should I merge it?"_s;
    const auto lines = [&](const QString &text) {
        return NoticeLines{u"shop"_s, u"Fix the tray icon"_s, text};
    };
    QCOMPARE(noticeLines(notice, true), lines(u"Should I merge it?"_s));
    // No picture says what it is about.
    QCOMPARE(noticeLines(notice, false), lines(u"Needs input: Should I merge it?"_s));
    // A guess always says that it is one.
    notice.kind = u"may_need_input"_s;
    QCOMPARE(noticeLines(notice, true), lines(u"May need input: Should I merge it?"_s));
    notice.question.clear();
    notice.kind = u"needs_input"_s;
    QCOMPARE(noticeLines(notice, true), lines(u"Needs input"_s));
    notice.kind = u"turn_finished"_s;
    QCOMPARE(noticeLines(notice, true), lines(u"Turn finished"_s));
    notice.kind = u"ci_failed"_s;
    notice.status.pull = u"example/shop/8"_s;
    notice.status.reason = SessionStatus::Reason::ChecksFailed;
    QCOMPARE(noticeLines(notice, true), lines(u"CI failed: #8: a check failed"_s));
    // Without a project it is as in the simple style.
    notice.project.clear();
    QCOMPARE(noticeLines(notice, true),
             (NoticeLines{u"CI failed: Fix the tray icon"_s, {}, u"#8: a check failed"_s}));
}

QTEST_GUILESS_MAIN(NoticesTest)
#include "tst_notices.moc"
