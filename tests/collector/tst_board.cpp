#include "FakeForges.h"
#include "TestBoard.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

using State = SessionState;

namespace
{

// Everything that the board tells, as one text to compare.
QByteArray everything(TestBoard &board)
{
    QJsonArray all;
    const QList<Session> sessions = board->sessions(true);
    for (const Session &session : sessions) {
        all.append(session.toJson());
        all.append(board->history(session.id, {}, 1000).toJson());
    }
    all.append(board->activity({}, 10'000).toJson());
    all.append(board->hours({}).toJson());
    all.append(board->hours(QDate(2026, 12, 17)).toJson());
    return QJsonDocument(all).toJson();
}

QStringList ids(const QList<Session> &sessions)
{
    QStringList ids;
    for (const Session &session : sessions)
        ids.append(session.id);
    return ids;
}

} // namespace

class BoardTest : public QObject
{
    Q_OBJECT

private slots:
    void theSameEventTwiceChangesNothing();
    void aKnownEventMakesNoSession();
    void theFirstMachineGetsASessionOfNone();
    void aClockAheadCountsAsNow();
    void keepsTheOrderOfAClockAhead();
    void lateEventsTakeTheirPlace();
    void survivesARestart();
    void tellsWhatChanged();
    void restsBeforeItIsNotLanded();
    void endsTheGraceByTheClock();
    void archivesAndBringsBack();
    void hidesWhatEndedEmpty();
    void onlyWhatIsNewBringsItBack();
    void aPlaceholderStaysOutOfSight();
    void goesStale();
    void endsAWaitOnCi();
    void pagesTheActivity();
    void filtersByTheStatusOfThen();
    void filtersByTheApprovalsOfThen();
    void filtersTheActivity();
    void refusesAnOddCursor();
    void tellsASessionsDays();
    void looksOnlyAtDaysWithSomething();
    void digestsAnHour();
    void aLateEventCorrectsItsHour();
    void leavesOldNewsOutOfTheDigest();
    void hoursFollowTheTimeZone();
    void countsWhatAnHoursPanelAsks();
    void categorizes();
    void refusesOddCategories();
    void namesAccounts();
    void deletingACategoryFollowsTheProjectAgain();
    void prunesWithoutChangingTheSessions();
    void keepsMyLastPromptWithoutTheLog();
    void ignoresWhatIsOlderThanTheLog();
    void prunesInSteps();
    void keepsTheLogForever();
    void keepsNotices();
};

void BoardTest::theSameEventTwiceChangesNothing()
{
    Script s(u"s1"_s);
    const QList<Event> events{s.start(kNoon), s.turn(kNoon + 1min), s.turnEnd(kNoon + 2min),
                              s.summary(kNoon + 3min, u"Adding a cart"_s)};
    TestBoard board;
    board.setTime(kNoon + 5min);
    board->apply(events + events);
    const QByteArray before = everything(board);
    QSignalSpy changed(&*board, &Board::sessionsChanged);
    for (const Event &event : events)
        board->apply({event});
    QCOMPARE(everything(board), before);
    QCOMPARE(changed.count(), 0);
    QCOMPARE(board.store().eventCount(), 4);
}

// The ID of one session's event again, under a new session.
void BoardTest::aKnownEventMakesNoSession()
{
    Script s(u"s1"_s);
    Script t(u"s2"_s);
    TestBoard board;
    const Event first = s.turn(kNoon);
    board->apply({first});
    Event again = t.turn(kNoon);
    again.id = first.id;
    board->apply({again});
    QCOMPARE(ids(board->sessions(true)), QStringList{s.key()});
    QCOMPARE(board.store().sessions().size(), 1);

    // What comes for it later is as if that had never been, also in one batch with it.
    board->apply({again, t.turn(kNoon + 1s)});
    QCOMPARE(board->session(t.key()).state, State::Working);
    board->apply({t.turnEnd(kNoon + 2s)});
    QCOMPARE(board->session(t.key()).state, State::Finished);
    const QByteArray before = everything(board);
    board.reopen();
    QCOMPARE(everything(board), before);
}

// Such as one whose machine was removed.
void BoardTest::theFirstMachineGetsASessionOfNone()
{
    Script s(u"s1"_s);
    TestBoard board;
    const Event first = s.turn(kNoon);
    board->apply({first});
    const EventSender laptop{.machine = 1, .name = u"laptop"_s, .others = {{2, u"desktop"_s}}};
    const EventSender desktop{.machine = 2, .name = u"desktop"_s, .others = {{1, u"laptop"_s}}};
    // What is there already says nothing of whose it is.
    QVERIFY(board->apply({first}, desktop).isEmpty());
    QVERIFY(board->apply({s.turnEnd(kNoon + 1s)}, laptop).isEmpty());
    const auto refused = board->apply({s.turn(kNoon + 2s)}, desktop);
    QCOMPARE(refused.keys(), QList<qsizetype>{0});
    QVERIFY(refused.first().contains(u"\"laptop\""_s));
    board.reopen();
    QCOMPARE(board->apply({s.turn(kNoon + 3s)}, desktop).size(), 1);
    QCOMPARE(board->session(s.key()).state, State::Finished);
    // The collector's own end of a wait takes no session.
    board->apply({s.turnEnd(kNoon + 4s, u"https://github.com/example/shop/pull/1"_s)}, laptop);
    board->endCiWait(s.key(), {}, u"merged"_s);
    QCOMPARE(board->apply({s.turn(kNoon + 5s)}, desktop).size(), 1);
    QVERIFY(board->apply({s.turn(kNoon + 5s)}, laptop).isEmpty());
}

void BoardTest::aClockAheadCountsAsNow()
{
    Script s(u"s1"_s);
    TestBoard board;
    // A little ahead is no wrong clock.
    const Event close = s.turn(kNoon + 10min);
    board->apply({close});
    QCOMPARE(board->session(s.key()).lastEventAt, close.time);

    Script t(u"s2"_s);
    Event far = t.end(timeFromText(u"9999-12-31T23:59:59Z"));
    far.lastSeenAt = far.time;
    board->apply({far});
    QCOMPARE(board->session(t.key()).lastEventAt, kNoon);
    QCOMPARE(board->session(t.key()).stateEventAt, kNoon);
    // Sent again later, as when the answer was lost.
    board.setTime(kNoon + 1h);
    board->apply({far});
    QCOMPARE(board->session(t.key()).lastEventAt, kNoon);
    board.reopen();
    QCOMPARE(board->session(t.key()).lastEventAt, kNoon);
    QCOMPARE(board.store().eventCount(), 2);

    // The clock was put right: what comes then is the newest.
    board->apply({t.turn(kNoon + 1h)});
    QCOMPARE(board->session(t.key()).state, State::Working);
    QCOMPARE(board->session(t.key()).lastEventAt, kNoon + 1h);
}

void BoardTest::keepsTheOrderOfAClockAhead()
{
    Script s(u"s1"_s);
    TestBoard board;
    // In one request and in the next, all in the same millisecond here.
    board->apply({s.end(kNoon + 24h), s.start(kNoon + 25h), s.turn(kNoon + 26h)});
    QCOMPARE(board->session(s.key()).state, State::Working);
    board->apply({s.turnEnd(kNoon + 27h)});
    QCOMPARE(board->session(s.key()).state, State::Finished);
    board->apply({s.turn(kNoon + 28h)});
    QCOMPARE(board->session(s.key()).state, State::Working);
    QCOMPARE(board->session(s.key()).lastEventAt, kNoon + 4ms);
    board.reopen();
    QCOMPARE(board->session(s.key()).state, State::Working);
}

void BoardTest::lateEventsTakeTheirPlace()
{
    Script s(u"s1"_s);
    Script t(u"s2"_s);
    QList<Event> events{s.start(kNoon),
                        s.turn(kNoon + 1min),
                        t.turn(kNoon + 2min),
                        s.subagent(EventType::SubagentStart, kNoon + 3min, u"a1"_s),
                        s.turnEnd(kNoon + 4min),
                        t.ask(kNoon + 5min, {}),
                        s.subagent(EventType::SubagentEnd, kNoon + 45min, u"a1"_s),
                        s.summary(kNoon + 46min, u"Adding a cart"_s),
                        t.tool(kNoon + 47min)};
    TestBoard inOrder;
    inOrder.setTime(kNoon + 1h);
    inOrder->apply(events);
    const QByteArray expected = everything(inOrder);

    std::sort(events.begin(), events.end(),
              [](const Event &a, const Event &b) { return a.id > b.id; });
    TestBoard backwards;
    backwards.setTime(kNoon + 48min);
    for (const Event &event : std::as_const(events)) {
        backwards.setTime(backwards.time() + 1min); // the clocks run in between
        backwards->tick();
        backwards->apply({event});
    }
    backwards.setTime(kNoon + 1h);
    QCOMPARE(everything(backwards), expected);
}

void BoardTest::survivesARestart()
{
    Script s(u"s1"_s);
    TestBoard board;
    board.setTime(kNoon + 1h);
    Event listed = s.tool(kNoon + 30s);
    listed.tasks = QList<Task>{{u"Build"_s, Task::Status::InProgress, kNoon + 30s}};
    board->apply({s.start(kNoon), listed, s.event(EventType::ContextCompact, kNoon + 50s),
                  s.turn(kNoon + 1min), s.ask(kNoon + 2min, u"Which one?"_s),
                  s.summary(kNoon + 3min, u"Adding a cart"_s)});
    board->setSessionCategory(s.key(), board->addCategory(u"Work"_s, {}).id);
    QVERIFY(board->session(s.key()).tasksMayBeOutOfDate());
    const QByteArray before = everything(board);
    board.reopen();
    QCOMPARE(everything(board), before);
    QCOMPARE(board->session(s.key()).tasksAt, kNoon + 30s);
    QCOMPARE(board->session(s.key()).compactedAt, kNoon + 50s);
}

void BoardTest::tellsWhatChanged()
{
    Script s(u"s1"_s);
    Script t(u"s2"_s);
    TestBoard board;
    QSignalSpy sessions(&*board, &Board::sessionsChanged);
    QSignalSpy activity(&*board, &Board::activityChanged);
    board->apply({s.turn(kNoon), t.turnEnd(kNoon), s.tool(kNoon + 1s)});
    QCOMPARE(sessions.count(), 1);
    QCOMPARE(sessions.takeFirst().first().value<QSet<QString>>(),
             (QSet<QString>{s.key(), t.key()}));
    QCOMPARE(activity.count(), 1);
    board.setTime(kNoon + 19min);
    board->tick();
    QCOMPARE(sessions.count(), 0);
    board.setTime(kNoon + 21min);
    board->tick();
    QCOMPARE(sessions.count(), 1); // stuck
    QCOMPARE(sessions.takeFirst().first().value<QSet<QString>>(), QSet<QString>{s.key()});
    QCOMPARE(activity.count(), 2);
    board->tick();
    QCOMPARE(sessions.count(), 0);
    // A new hour alone changes what the hours show.
    board.setTime(kNoon + 1h);
    board->tick();
    QCOMPARE(activity.count(), 3);
}

// Work without a pull request is told only after 30 minutes, whatever the minute of the pull
// requests is set to.
void BoardTest::restsBeforeItIsNotLanded()
{
    Script s(u"s1"_s);
    RepoStatus known;
    known.dir = u"."_s;
    known.repo = u"github.com/example/shop"_s;
    known.commit.emplace().status = u"not_pushed"_s;
    FakeForges forges;
    forges.statuses.insert(s.key(), {known});
    Event turn = s.turn(kNoon);
    Repo repo;
    repo.dir = known.dir;
    repo.repo = known.repo;
    repo.branch = u"cart"_s;
    repo.headSha = u"a1"_s;
    repo.isWorktree = true;
    turn.repos = {repo};
    Rules rules;
    rules.prAfterWork = 0ms;
    TestBoard board(rules);
    board->setForges(&forges);
    using Kind = SessionStatus::Kind;

    board->apply({turn, s.turnEnd(kNoon + 1min)});
    board.setTime(kNoon + 30min + 59s);
    board->tick();
    Session session = board->session(s.key());
    QCOMPARE(session.status.kind, Kind::Finished);
    QVERIFY(!session.work);
    QSignalSpy sessions(&*board, &Board::sessionsChanged);
    board.setTime(kNoon + 31min);
    board->tick();
    QCOMPARE(sessions.count(), 1);
    QCOMPARE(sessions.takeFirst().first().value<QSet<QString>>(), QSet<QString>{s.key()});
    session = board->session(s.key());
    QCOMPARE(session.status.kind, Kind::Finished);
    QCOMPARE(session.work->kind, WorkStatus::Kind::NotLanded);
    board.setTime(kNoon + 32min);
    board->tick();
    QCOMPARE(sessions.count(), 0);
}

// A trouble of its pull requests is left a minute after the session stopped (M20). The tick that
// sees it sends the session on the stream.
void BoardTest::endsTheGraceByTheClock()
{
    Script s(u"s1"_s);
    PullStatus pull;
    pull.number = 8;
    pull.url = u"https://github.com/example/shop/pull/8"_s;
    pull.state = u"open"_s;
    pull.mergeable = u"conflicting"_s;
    RepoStatus repo;
    repo.dir = u"."_s;
    repo.repo = u"github.com/example/shop"_s;
    repo.pulls = {pull};
    FakeForges forges;
    forges.statuses.insert(s.key(), {repo});
    TestBoard board(withoutNewsLimit()); // its end is a change of its own
    board->setForges(&forges);
    using Kind = SessionStatus::Kind;

    board->apply({s.turn(kNoon)});
    Session session = board->session(s.key());
    QCOMPARE(session.status.kind, Kind::Working);
    QCOMPARE(session.work->kind, WorkStatus::Kind::PullBlocked);
    QVERIFY(!session.work->isLeft);
    QVERIFY(!dependsOnMe(session));

    board->apply({s.turnEnd(kNoon + 1min)});
    board.setTime(kNoon + 1min + 15s);
    board->tick(); // the finished turn is news, which is a change of its own
    QSignalSpy sessions(&*board, &Board::sessionsChanged);
    board.setTime(kNoon + 1min + 59s);
    board->tick();
    QCOMPARE(sessions.count(), 0);
    session = board->session(s.key());
    QCOMPARE(session.status.kind, Kind::Finished);
    QVERIFY(!session.work->isLeft);
    QVERIFY(!dependsOnMe(session));

    board.setTime(kNoon + 2min);
    board->tick();
    QCOMPARE(sessions.count(), 1);
    QCOMPARE(sessions.takeFirst().first().value<QSet<QString>>(), QSet<QString>{s.key()});
    session = board->session(s.key());
    QCOMPARE(session.status.kind, Kind::Finished);
    QCOMPARE(session.work->kind, WorkStatus::Kind::PullBlocked);
    QVERIFY(session.work->isLeft);
    board.setTime(kNoon + 3min);
    board->tick();
    QCOMPARE(sessions.count(), 0);

    // A session that left no trouble is not sent for it.
    forges.statuses.clear();
    board.setTime(kNoon + 5min);
    board->apply({s.turn(kNoon + 4min), s.turnEnd(kNoon + 5min)});
    board.setTime(kNoon + 5min + 15s);
    board->tick(); // news again
    sessions.clear();
    board.setTime(kNoon + 7min);
    board->tick();
    QCOMPARE(sessions.count(), 0);
    board->setForges(nullptr);
}

void BoardTest::onlyWhatIsNewBringsItBack()
{
    TestBoard board;
    Script s(u"s1"_s);
    const auto ended = [&s](Time time) {
        Event event = s.turnEnd(time);
        event.turnId = u"t1"_s;
        return event;
    };
    board->apply({s.turn(kNoon), ended(kNoon + 1min)});
    board->setArchived(s.key(), true);
    board.setTime(kNoon + 2h);
    board->apply({ended(kNoon + 2h)}); // which it said before
    QVERIFY(board->session(s.key()).archived);
    board->apply({s.summary(kNoon + 2h, u"Adding a cart"_s)});
    QVERIFY(board->session(s.key()).archived);
    QCOMPARE(board->session(s.key()).summary, u"Adding a cart"_s);
    board->apply({s.turn(kNoon + 2h)});
    QVERIFY(!board->session(s.key()).archived);
}

void BoardTest::archivesAndBringsBack()
{
    Script s(u"s1"_s);
    Script idle(u"s2"_s);
    TestBoard board;
    board->apply({s.turn(kNoon), s.end(kNoon + 1min), idle.turnEnd(kNoon)});
    board.setTime(kNoon + 1h);
    board->tick();
    QVERIFY(!board->session(s.key()).archived);
    board.setTime(kNoon + 1h + 1min);
    board->tick();
    QVERIFY(board->session(s.key()).archived);
    QCOMPARE(ids(board->sessions(false)), QStringList{idle.key()});
    QCOMPARE(board->sessions(true).size(), 2);

    // Bringing it back by hand starts its clock again, also after a restart.
    board->setArchived(s.key(), false);
    board.reopen();
    board->tick();
    QVERIFY(!board->session(s.key()).archived);
    board.setTime(board.time() + 1h);
    board->tick();
    QVERIFY(board->session(s.key()).archived);

    // A late event from before its end does not bring it back, a new one does.
    board->apply({s.tool(kNoon + 30s)});
    QVERIFY(board->session(s.key()).archived);
    board->apply({s.turn(board.time())});
    QVERIFY(!board->session(s.key()).archived);

    board.setTime(kNoon + std::chrono::days(7));
    board->tick();
    QVERIFY(board->session(idle.key()).archived);
    QVERIFY_THROWS_EXCEPTION(RequestError, board->setArchived(u"claude:none"_s, true));
}

void BoardTest::hidesWhatEndedEmpty()
{
    Script s(u"s1"_s);
    Script lone(u"s2"_s);
    Script used(u"s3"_s);
    TestBoard board;
    board->apply({s.start(kNoon), used.start(kNoon), used.turn(kNoon + 1s)});
    QCOMPARE(board->sessions(false).size(), 2); // open, it may yet be asked something
    board->apply({s.end(kNoon + 20s), lone.end(kNoon), used.end(kNoon + 2min)});
    QCOMPARE(ids(board->sessions(false)), QStringList{used.key()});
    QVERIFY(board->session(s.key()).archived);
    QVERIFY(board->session(lone.key()).archived);
    QCOMPARE(board->sessions(true).size(), 3);
    const ActivityPage feed = board->activity({}, 100);
    QVERIFY(std::all_of(feed.entries.begin(), feed.entries.end(),
                        [&](const Activity &a) { return a.sessionId == used.key(); }));
    QCOMPARE(board->history(s.key(), {}, 100).page.entries.size(), 2);

    // After a restart too.
    board.reopen();
    QCOMPARE(ids(board->sessions(false)), QStringList{used.key()});

    // A prompt that comes late shows that it was asked something.
    board->apply({s.turn(kNoon + 10s)});
    QVERIFY(!board->session(s.key()).archived);

    // Brought back by hand, it stays.
    board.setTime(kNoon + 5min);
    board->setArchived(lone.key(), false);
    QVERIFY(!board->session(lone.key()).archived);
    board->tick();
    QVERIFY(!board->session(lone.key()).archived);
}

void BoardTest::aPlaceholderStaysOutOfSight()
{
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.summary(kNoon, u"Adding a cart"_s)});
    QVERIFY(board->sessions(false).isEmpty());
    board.reopen();
    QVERIFY(board->sessions(false).isEmpty());
    board->apply({s.turn(kNoon - 1min)}); // its start comes late
    QCOMPARE(ids(board->sessions(false)), QStringList{s.key()});
    QCOMPARE(board->session(s.key()).summary, u"Adding a cart"_s);
}

void BoardTest::goesStale()
{
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.turn(kNoon)});
    board.setTime(kNoon + 1h);
    QVERIFY(board->session(s.key()).stuck);
    QSignalSpy sessions(&*board, &Board::sessionsChanged);
    board.setTime(kNoon + 12h);
    board->tick();
    QCOMPARE(sessions.count(), 1);
    QVERIFY(board->session(s.key()).stale);
    QVERIFY(!board->session(s.key()).stuck); // one of them is enough
    board->apply({s.end(board.time())});
    QVERIFY(!board->session(s.key()).stale);
}

void BoardTest::endsAWaitOnCi()
{
    const QString pull = u"https://github.com/example/shop/pull/4"_s;
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.turn(kNoon), s.turnEnd(kNoon + 1min, pull)});
    board.setTime(kNoon + 5min);
    board->endCiWait(s.key(), u"https://github.com/example/shop/pull/3"_s, u"merged"_s);
    QCOMPARE(board->session(s.key()).state, State::Background);
    board->endCiWait(s.key(), pull, u"merged"_s);
    QCOMPARE(board->session(s.key()).state, State::Finished);
    QCOMPARE(board->activity({}, 1).entries.first().detail, u"merged"_s);
    const qint64 count = board.store().eventCount();
    board->endCiWait(s.key(), pull, u"merged"_s);
    QCOMPARE(board.store().eventCount(), count);
    // It is in the log, so a late event does not bring the wait back.
    board->apply({s.tool(kNoon + 30s)});
    QCOMPARE(board->session(s.key()).state, State::Finished);
}

void BoardTest::pagesTheActivity()
{
    Script s(u"s1"_s);
    Script t(u"s2"_s);
    TestBoard board;
    board.setTime(kNoon + 1h);
    QList<Event> events;
    for (int i = 0; i < 10; ++i) {
        const Time time = kNoon + std::chrono::minutes(i / 2); // many at the same time
        events << s.turn(time) << s.turnEnd(time) << t.turn(time) << t.turnEnd(time);
    }
    board->apply(events);
    const ActivityPage all = board->activity({}, 1000);
    QVERIFY(all.more.isEmpty());
    QVERIFY(all.entries.size() > 15);
    QVERIFY(std::is_sorted(all.entries.begin(), all.entries.end(),
                           [](const Activity &a, const Activity &b) { return a.time > b.time; }));
    QStringList expected;
    for (const Activity &entry : all.entries)
        expected.append(entry.cursor);
    QStringList seen;
    QString before;
    do {
        const ActivityPage page = board->activity(before, 3);
        QVERIFY(!page.entries.isEmpty());
        for (const Activity &entry : page.entries)
            seen.append(entry.cursor);
        before = page.more;
    } while (!before.isEmpty());
    QCOMPARE(seen, expected);
}

// The status goes by what was so then, and "set aside" by what is so now.
void BoardTest::filtersByTheStatusOfThen()
{
    Script s(u"s1"_s);
    TestBoard board;
    board.setTime(kNoon + 1h);
    board->apply({s.turn(kNoon), s.turnEnd(kNoon + 5min, u"ci"_s),
                  s.event(EventType::CiWaitEnd, kNoon + 10min)});
    const auto count = [&board](const SessionFilter::Field &status) {
        SessionFilter filter;
        filter.status = status;
        return board->activity({}, 100, filter).entries.size();
    };
    QCOMPARE(count({}), 3);
    QCOMPARE(count({{u"working"_s}, {}}), 1);
    QCOMPARE(count({{u"waiting"_s}, {}}), 1);
    QCOMPARE(count({{u"background"_s}, {}}), 0);
    QCOMPARE(count({{u"finished"_s}, {}}), 1);
    QCOMPARE(count({{}, {u"waiting"_s}}), 2);
    QCOMPARE(count({{u"set_aside"_s}, {}}), 0);
    QCOMPARE(count({{}, {u"set_aside"_s}}), 3);
}

// Also once the session has long gone on.
void BoardTest::filtersByTheApprovalsOfThen()
{
    Script s(u"s1"_s);
    TestBoard board;
    board.setTime(kNoon + 1h);
    board->apply({s.turn(kNoon), s.ask(kNoon + 1min, u"Run git push?"_s), s.tool(kNoon + 2min),
                  s.question(kNoon + 3min, u"Which one?"_s), s.turn(kNoon + 4min),
                  s.turnEnd(kNoon + 5min)});
    const auto times = [&board](const SessionFilter::Field &status) {
        SessionFilter filter;
        filter.status = status;
        QList<Time> found;
        for (const Activity &entry :
             board->activity({}, 100, filter, ActivityKind::State).entries) {
            if (entry.state == SessionState::NeedsInput)
                found.prepend(entry.time);
        }
        return found;
    };
    const QList<Time> both{kNoon + 1min, kNoon + 3min};
    QCOMPARE(times({}), both);
    QCOMPARE(times({{u"needs_you"_s}, {}}), both);
    QCOMPARE(times({{u"needs_approval"_s}, {}}), QList<Time>{kNoon + 1min});
    QCOMPARE(times({{u"needs_you"_s}, {u"needs_approval"_s}}), QList<Time>{kNoon + 3min});
}

void BoardTest::filtersTheActivity()
{
    Script shop(u"s1"_s);
    Script tools(u"s2"_s, u"example/tools"_s);
    TestBoard board;
    board.setTime(kNoon + 1h);
    board->apply({shop.turn(kNoon), shop.turnEnd(kNoon + 40min), tools.turn(kNoon + 50min)});
    SessionFilter filter;
    filter.project.include = {u"example/shop"_s};
    QCOMPARE(board->activity({}, 100, filter).entries.size(), 3); // stuck in between
    // By the status it had then.
    filter.status.include = {u"working"_s};
    QCOMPARE(board->activity({}, 100, filter).entries.size(), 2);
    filter.status = {{u"finished"_s}, {}};
    QCOMPARE(board->activity({}, 100, filter).entries.size(), 1);
    filter = {};
    filter.maxAge = 15min;
    QCOMPARE(board->activity({}, 100, filter).entries.size(), 1);

    // By whether something happens in the session now, also for its entries of before. One turn has
    // ended, and the other goes on.
    filter = {};
    filter.active.include = {u"now"_s};
    const ActivityPage active = board->activity({}, 100, filter);
    QVERIFY(!active.entries.isEmpty());
    for (const Activity &entry : active.entries)
        QCOMPARE(entry.sessionId, tools.key());
    board.setTime(kNoon + 2h); // possibly stuck
    QVERIFY(board->activity({}, 100, filter).entries.isEmpty());
    board.setTime(kNoon + 24h); // stale, so not stuck
    QVERIFY(board->activity({}, 100, filter).entries.isEmpty());

    // By what I say of the session now.
    board->setAttention(tools.key(), u"muted"_s, {});
    filter = {};
    filter.attention.include = {u"muted"_s};
    const ActivityPage muted = board->activity({}, 100, filter);
    QVERIFY(!muted.entries.isEmpty());
    for (const Activity &entry : muted.entries)
        QCOMPARE(entry.sessionId, tools.key());
    filter.attention = {{}, {u"muted"_s}};
    QCOMPARE(board->activity({}, 100, filter).entries.size(), 3);
}

void BoardTest::refusesAnOddCursor()
{
    TestBoard board;
    for (const QString &cursor : {u"x"_s, u"1.2"_s, u"a.b.c"_s, u"."_s, u".."_s})
        QVERIFY_THROWS_EXCEPTION(RequestError, board->activity(cursor, 10));
}

void BoardTest::tellsASessionsDays()
{
    Script s(u"s1"_s);
    TestBoard board;
    const Time midnight = kNoon + 12h;
    board.setTime(midnight + 72h);
    board->apply({s.turn(midnight - 10min), s.tool(midnight), s.turnEnd(midnight + 5min),
                  s.end(midnight + 6min)});
    const SessionHistory history = board->history(s.key(), {}, 100);
    QVERIFY(!history.startIsCut);
    QCOMPARE(history.page.entries.size(), 3);
    QCOMPARE(history.days.size(), 2);
    QCOMPARE(history.days.at(0).day, u"2026-12-19"_s);
    // The minute after the finished turn is idle: it asked nothing.
    QVERIFY(history.days.at(0).times == (WorkTimes{5 * 60, 0, 60}));
    QCOMPARE(history.days.at(1).day, u"2026-12-18"_s);
    QVERIFY(history.days.at(1).times == (WorkTimes{10 * 60, 0, 0}));
    QVERIFY_THROWS_EXCEPTION(RequestError, board->history(u"claude:none"_s, {}, 10));
}

// A machine whose clock was decades behind, and a session that was left alone for a year.
void BoardTest::looksOnlyAtDaysWithSomething()
{
    Script s(u"s1"_s);
    Rules rules;
    rules.keepEvents = 0ms;
    TestBoard board(rules);
    const Time old = timeFromText(u"1970-01-02T12:00:00Z");
    board->apply({s.turn(old), s.turnEnd(old + 5min), s.turn(kNoon - 24h * 365),
                  s.turnEnd(kNoon - 24h * 365 + 5min), s.turn(kNoon - 5min)});
    const SessionHistory history = board->history(s.key(), {}, 100);
    QCOMPARE(history.page.entries.size(), 5);
    // Each time the days of a month after it, as it was idle on them.
    QCOMPARE(history.days.size(), 1 + 2 * 32);
    QCOMPARE(history.days.first().day, u"2026-12-18"_s);
    QCOMPARE(history.days.first().times.worked, 5 * 60);
    QCOMPARE(history.days.at(1).day, u"2026-01-18"_s);
    QCOMPARE(history.days.at(32).day, u"2025-12-18"_s);
    QCOMPARE(history.days.at(32).times.worked, 5 * 60);
    QCOMPARE(history.days.last().day, u"1970-01-02"_s);

    // Whatever was sent, there is an end.
    QList<Event> events;
    for (Time time = old; time < kNoon; time += 24h * 20)
        events += {s.turn(time), s.turnEnd(time + 5min)};
    board->apply(events);
    QCOMPARE(board->history(s.key(), {}, 100).days.size(), 1000);
}

void BoardTest::digestsAnHour()
{
    Script a(u"a"_s, u"example/tools"_s);
    Script b(u"b"_s);
    Script c(u"c"_s);
    Script d(u"d"_s);
    TestBoard board;
    board.setTime(kNoon + 65min);
    board->apply({a.turn(kNoon), a.summary(kNoon + 1min, u"Old"_s),
                  a.summary(kNoon + 2min, u"New"_s), a.turnEnd(kNoon + 10min), b.turn(kNoon),
                  b.summary(kNoon + 3min, u"Asking"_s), b.ask(kNoon + 5min, {}), c.turn(kNoon),
                  c.summary(kNoon + 4min, u"Closing"_s), c.end(kNoon + 20min),
                  d.turn(kNoon + 30min),
                  // After the hour: it must not show in it.
                  b.tool(kNoon + 61min), a.summary(kNoon + 62min, u"Later"_s)});
    const HoursDay day = board->hours({}, {}, {.list = HoursCount::List::SummaryOrWorked});
    QCOMPARE(day.day, u"2026-12-18"_s);
    QCOMPARE(day.today, u"2026-12-18"_s);
    QCOMPARE(day.firstDay, u"2026-12-18"_s);
    QCOMPARE(day.hours.size(), 2);
    QVERIFY(day.hours.at(0).isCurrent);
    QCOMPARE(day.hours.at(0).lines.size(), 1);

    const Hour &noon = day.hours.at(1);
    QVERIFY(noon.start == kNoon);
    QVERIFY(noon.end == kNoon + 1h);
    QCOMPARE(noon.lines.size(), 3);
    // By project, then the newest summary first.
    QCOMPARE(noon.lines.at(0).summary, u"Closing"_s);
    QCOMPARE(noon.lines.at(0).state, State::Ended);
    QCOMPARE(noon.lines.at(1).summary, u"Asking"_s);
    QCOMPARE(noon.lines.at(1).state, State::NeedsInput);
    QCOMPARE(noon.lines.at(2).summary, u"New"_s);
    QCOMPARE(noon.lines.at(2).state, State::Finished);
    QCOMPARE(noon.needsInput, 1);
    QCOMPARE(noon.stuck, 1); // d, since 12:50
    QCOMPARE(noon.ended, 1);
    QCOMPARE(noon.workedSeconds, (10 + 5 + 20 + 20) * 60);
    QCOMPARE(noon.sessions.size(), 4);
    QVERIFY(noon.sessions.first().times.worked == 20 * 60);
}

// The answer to "what about an hour that was digested already?": it is worked out again.
void BoardTest::aLateEventCorrectsItsHour()
{
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.turn(kNoon), s.summary(kNoon + 1min, u"Old"_s)});
    board.setTime(kNoon + 3h);
    const HoursDay before = board->hours({});
    QCOMPARE(before.hours.last().lines.first().summary, u"Old"_s);
    QCOMPARE(before.hours.last().stuck, 1);
    QSignalSpy activity(&*board, &Board::activityChanged);
    board->apply({s.summary(kNoon + 5min, u"New"_s), s.end(kNoon + 10min)});
    QCOMPARE(activity.count(), 1);
    const HoursDay after = board->hours({});
    QCOMPARE(after.hours.last().lines.first().summary, u"New"_s);
    QCOMPARE(after.hours.last().lines.first().state, State::Ended);
    QCOMPARE(after.hours.last().stuck, 0);
    QCOMPARE(after.hours.last().ended, 1);
    QCOMPARE(after.hours.last().workedSeconds, 10 * 60);
}

void BoardTest::leavesOldNewsOutOfTheDigest()
{
    Script s(u"s1"_s);
    Script put(u"s2"_s);
    TestBoard board;
    const Time day = kNoon - 12h;
    board->apply({s.turn(day), s.ask(day + 1min, {}), put.ask(day + 1min, {})});
    board->setArchived(put.key(), true);
    board.setTime(kNoon + 1h);
    Script later(u"s3"_s);
    board->apply({later.turn(kNoon), later.end(kNoon + 1min), later.turn(day + 2h),
                  later.turnEnd(day + 2h + 1min)});
    const QList<Hour> hours = board->hours({}).hours;
    QCOMPARE(hours.size(), 4); // the current one has only begun
    QVERIFY(hours.at(0).isCurrent);
    QCOMPARE(hours.at(3).needsInput, 1); // not the one that I put away
    QCOMPARE(hours.at(1).needsInput, 0); // stale by then
}

void BoardTest::hoursFollowTheTimeZone()
{
    Script s(u"s1"_s);
    // 5 h 30 min east of UTC: its hours begin at the half hours of UTC.
    TestBoard board({}, QTimeZone::fromSecondsAheadOfUtc(5 * 3600 + 1800));
    const Time midnight = timeFromText(u"2026-12-18T18:30:00Z");
    board.setTime(midnight + 2h);
    board->apply({s.turn(midnight - 10min), s.end(midnight + 10min)});
    const HoursDay today = board->hours({});
    QCOMPARE(today.day, u"2026-12-19"_s);
    QCOMPARE(today.firstDay, u"2026-12-18"_s);
    QVERIFY(today.hours.last().start == midnight);
    QCOMPARE(today.hours.last().workedSeconds, 10 * 60);
    const HoursDay yesterday = board->hours(QDate(2026, 12, 18));
    QCOMPARE(yesterday.hours.size(), 1);
    QVERIFY(yesterday.hours.first().end == midnight);
}

// docs/milestones.md, M19 "Hours settings": one invented day, through each setting.
void BoardTest::countsWhatAnHoursPanelAsks()
{
    const Time day = kNoon - 12h;
    Script done(u"done"_s);     // a finished turn, left overnight
    Script asks(u"asks"_s);     // a question, left overnight
    Script leads(u"leads"_s);   // mostly coordinates a subagent
    Script summed(u"summed"_s); // barely works, and its summary changes
    TestBoard board;
    board.setTime(day + 23h + 30min);
    board->apply(
        {done.turn(day + 9h), done.tool(day + 9h + 10min), done.turnEnd(day + 9h + 20min),
         asks.turn(day + 10h), asks.question(day + 10h + 10min, u"Which one?"_s),
         leads.turn(day + 13h), leads.subagent(EventType::SubagentStart, day + 13h + 5min, u"x1"_s),
         leads.turnEnd(day + 13h + 10min), leads.tool(day + 13h + 25min, u"x1"_s),
         leads.tool(day + 13h + 40min, u"x1"_s),
         leads.subagent(EventType::SubagentEnd, day + 13h + 50min, u"x1"_s), summed.turn(day + 15h),
         summed.turnEnd(day + 15h + 30s), summed.summary(day + 15h + 20min, u"Renamed a file"_s)});

    const auto starts = [&](const HoursDay &hours) {
        QList<int> found;
        for (const Hour &hour : hours.hours)
            found.prepend(int((hour.start - day) / 1h));
        return found;
    };
    const auto at = [&](const HoursDay &hours, int of) {
        const auto found = std::ranges::find_if(hours.hours, [&](const Hour &hour) {
            return hour.start == day + std::chrono::hours(of);
        });
        return found == hours.hours.end() ? Hour() : *found;
    };
    const auto counted = [](const Hour &hour, const QString &id) -> qint64 {
        const auto found = std::ranges::find_if(hour.sessions, [&](const HourSession &session) {
            return session.sessionId.endsWith(id);
        });
        return found == hour.sessions.end() ? -1 : found->countedSeconds;
    };

    // Also those whose summary changed. The finished turn and the question are not working, so no
    // hour after theirs has them.
    const HoursDay before =
        board->hours({}, {}, {.least = 0s, .list = HoursCount::List::SummaryOrWorked});
    QCOMPARE(starts(before), (QList<int>{9, 10, 13, 15, 23}));
    QCOMPARE(at(before, 9).countedSeconds, 20 * 60);
    QCOMPARE(at(before, 10).countedSeconds, 10 * 60);
    QCOMPARE(at(before, 13).countedSeconds, 50 * 60);
    QCOMPARE(at(before, 13).sessions.first().times.background, 40 * 60);
    QCOMPARE(at(before, 15).lines.size(), 1);
    QCOMPARE(counted(at(before, 15), u"summed"_s), 30);

    // The default: those that worked a minute at least. The hour of the summary is left out.
    const HoursDay worked = board->hours({}, {}, HoursCount());
    QCOMPARE(starts(worked), (QList<int>{9, 10, 13, 23}));
    QCOMPARE(at(worked, 13).countedSeconds, 50 * 60);

    // Background off: the subagent's time is idle.
    HoursCount alone;
    alone.background = false;
    const Hour lead = at(board->hours({}, {}, alone), 13);
    QCOMPARE(lead.countedSeconds, 10 * 60);
    QCOMPARE(lead.workedSeconds, 50 * 60);
    QCOMPARE(lead.sessions.first().times.background, 40 * 60);

    // Waiting for my answer counts too, for 30 minutes at most: not the night. The finished turn
    // asked nothing, so it adds nothing.
    HoursCount waits;
    waits.waiting = true;
    const HoursDay waited = board->hours({}, {}, waits);
    QCOMPARE(starts(waited), (QList<int>{9, 10, 13, 23}));
    QCOMPARE(at(waited, 9).countedSeconds, 20 * 60);
    QCOMPARE(at(waited, 10).countedSeconds, (10 + 30) * 60);
    QCOMPARE(at(waited, 10).workedSeconds, 10 * 60);
    waits.longestWait = 0s; // no limit
    const HoursDay night = board->hours({}, {}, waits);
    QCOMPARE(at(night, 10).countedSeconds, 60 * 60);
    QCOMPARE(at(night, 22).countedSeconds, 60 * 60);
    QCOMPARE(counted(at(night, 22), u"done"_s), -1);

    // The minimum.
    HoursCount any;
    any.least = 0s;
    QCOMPARE(starts(board->hours({}, {}, any)), (QList<int>{9, 10, 13, 15, 23}));
    HoursCount most;
    most.least = 15min;
    QCOMPARE(starts(board->hours({}, {}, most)), (QList<int>{9, 13, 23}));
    // Which sessions are listed changes nothing in what the heading counts.
    QCOMPARE(at(board->hours({}, {}, most), 13).needsInput, 1);

    // A finished turn counts as idle in the session's own times too.
    const QList<Session> sessions = board->sessions(false);
    const auto finished = std::ranges::find_if(
        sessions, [&](const Session &session) { return session.id == done.key(); });
    QVERIFY(finished != sessions.end());
    QCOMPARE(finished->times.waiting, 0);
    QCOMPARE(finished->times.worked, 20 * 60);
    QCOMPARE(finished->status.kind, SessionStatus::Kind::Finished);
}

void BoardTest::categorizes()
{
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.turn(kNoon)});
    QSignalSpy sessions(&*board, &Board::sessionsChanged);
    QSignalSpy categories(&*board, &Board::categoriesChanged);
    const Category work = board->addCategory(u"  Work  "_s, {});
    QCOMPARE(work.name, u"Work"_s);
    const Category home = board->addCategory(u"Home"_s, u"#ABCDEF"_s);
    QCOMPARE(home.color, u"#abcdef"_s);
    QVERIFY(board->addCategory(u"Third"_s, {}).color != work.color);
    QCOMPARE(categories.count(), 3);
    QCOMPARE(sessions.count(), 0); // none of them changed

    using Source = SessionCategory::Source;
    QCOMPARE(board->session(s.key()).category.source, Source::None);
    board->setProjectCategory(u"example/shop"_s, work.id);
    QCOMPARE(sessions.count(), 1);
    QCOMPARE(board->session(s.key()).category.source, Source::Project);
    QCOMPARE(board->session(s.key()).category.name, u"Work"_s);
    board->setSessionCategory(s.key(), home.id);
    QCOMPARE(board->session(s.key()).category.name, u"Home"_s);
    board->setSessionCategory(s.key(), 0); // Uncategorized, by hand
    QCOMPARE(board->session(s.key()).category.source, Source::Manual);
    QCOMPARE(board->session(s.key()).category.name, QString());
    board->setSessionCategory(s.key(), std::nullopt);
    QCOMPARE(board->session(s.key()).category.name, u"Work"_s);

    board->updateCategory(work.id, u"Job"_s, std::nullopt);
    QCOMPARE(board->session(s.key()).category.name, u"Job"_s);
    QCOMPARE(board->session(s.key()).category.color, work.color);
    board->setProjectCategory(u"example/shop"_s, 0);
    QCOMPARE(board->session(s.key()).category.source, Source::None);
    QList<qint64> order;
    for (const Category &category : board->categories().categories)
        order.prepend(category.id);
    board->orderCategories(order);
    QCOMPARE(board->categories().categories.first().name, u"Third"_s);
    QCOMPARE(board->categories().categories.last().name, u"Job"_s);
}

void BoardTest::refusesOddCategories()
{
    TestBoard board;
    const Category work = board->addCategory(u"Ärger"_s, {});
    const auto refuses = [](RequestError::Kind kind, auto ask) {
        try {
            ask();
        } catch (const RequestError &error) {
            return error.kind() == kind;
        }
        return false;
    };
    using Kind = RequestError::Kind;
    QVERIFY(refuses(Kind::Invalid, [&] { board->addCategory(u" "_s, {}); }));
    QVERIFY(refuses(Kind::Invalid, [&] { board->addCategory(QString(65, u'x'), {}); }));
    QVERIFY(refuses(Kind::Invalid, [&] { board->addCategory(u"A"_s, u"red"_s); }));
    QVERIFY(refuses(Kind::Conflict, [&] { board->addCategory(u"äRGER"_s, {}); }));
    QVERIFY(refuses(Kind::NotFound, [&] { board->updateCategory(99, u"A"_s, {}); }));
    QVERIFY(refuses(Kind::NotFound, [&] { board->deleteCategory(99); }));
    QVERIFY(refuses(Kind::Invalid, [&] { board->orderCategories({}); }));
    QVERIFY(refuses(Kind::Invalid, [&] { board->orderCategories({work.id, work.id}); }));
    QVERIFY(refuses(Kind::Invalid, [&] { board->setProjectCategory(u"example/shop"_s, 99); }));
    QVERIFY(refuses(Kind::NotFound, [&] { board->setSessionCategory(u"claude:x"_s, 0); }));
    board->updateCategory(work.id, u"ärger"_s, {}); // its own name in another case
    QCOMPARE(board->categories().categories.size(), 1);
}

void BoardTest::namesAccounts()
{
    const auto of = [](Event event, const QString &id, const QString &machine,
                       const QString &place) {
        event.accountId = id;
        event.machine = machine;
        event.accountPlace = place;
        return event;
    };
    const QString work = u"0a1b"_s;
    const QString home = u"2c3d"_s;
    Script one(u"s1"_s);
    Script two(u"s2"_s);
    Script three(u"s3"_s);
    TestBoard board;
    board.setTime(kNoon + 10min);
    board->apply({of(one.turn(kNoon), work, u"laptop"_s, u"~/.claude"_s),
                  of(two.turn(kNoon + 1min), work, u"desktop"_s, u"~/.claude-work"_s),
                  of(three.turn(kNoon + 2min), home, u"desktop"_s, u"~/.claude"_s)});
    // The folders' names say nothing, so nothing is shown until there is a name.
    QCOMPARE(board->session(one.key()).account, QString());
    QCOMPARE(
        board->accounts(),
        (QList<Account>{{home, u"claude"_s, {}, {{u"desktop"_s, u"~/.claude"_s}}},
                        {work,
                         u"claude"_s,
                         {},
                         {{u"desktop"_s, u"~/.claude-work"_s}, {u"laptop"_s, u"~/.claude"_s}}}}));

    QSignalSpy changed(&*board, &Board::sessionsChanged);
    QSignalSpy activity(&*board, &Board::activityChanged);
    board->setAccountName(work, u"  the  office "_s);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(changed[0][0].value<QSet<QString>>(), QSet({one.key(), two.key()}));
    QCOMPARE(activity.count(), 1);
    board->setAccountName(work, u"the office"_s); // no change
    QCOMPARE(changed.count(), 1);
    const auto check = [&] {
        QCOMPARE(board->session(one.key()).account, u"the office"_s);
        QCOMPARE(board->session(two.key()).account, u"the office"_s);
        QCOMPARE(board->session(three.key()).account, QString());
        QCOMPARE(board->accounts()[1].name, u"the office"_s);
        SessionFilter filter;
        filter.account.include = {u"the office"_s};
        const ActivityPage page = board->activity({}, 100, filter);
        QCOMPARE(page.entries.size(), 2);
        QCOMPARE(page.entries[0].account, u"the office"_s);
    };
    check();
    if (QTest::currentTestFailed())
        return;
    board.reopen();
    check();
    if (QTest::currentTestFailed())
        return;

    board->setAccountName(home, u"the office"_s); // two of them can be one to me
    QCOMPARE(board->session(three.key()).account, u"the office"_s);
    board->setAccountName(work, {});
    QCOMPARE(board->session(one.key()).account, QString());
    QVERIFY_THROWS_EXCEPTION(RequestError, board->setAccountName(u"none"_s, u"x"_s));
    QVERIFY_THROWS_EXCEPTION(RequestError, board->setAccountName({}, u"x"_s));
    QVERIFY_THROWS_EXCEPTION(RequestError, board->setAccountName(work, QString(65, u'x')));
    board->setAccountName(work, QString(64, u'x'));
}

void BoardTest::deletingACategoryFollowsTheProjectAgain()
{
    Script s(u"s1"_s);
    TestBoard board;
    board->apply({s.turn(kNoon)});
    const Category work = board->addCategory(u"Work"_s, {});
    const Category home = board->addCategory(u"Home"_s, {});
    board->setProjectCategory(u"example/shop"_s, work.id);
    board->setSessionCategory(s.key(), home.id);
    board->deleteCategory(home.id);
    QCOMPARE(board->session(s.key()).category.name, u"Work"_s);
    board.reopen();
    QCOMPARE(board->session(s.key()).category.name, u"Work"_s);
    board->deleteCategory(work.id);
    QCOMPARE(board->session(s.key()).category, SessionCategory());
    QVERIFY(board->categories().projects.isEmpty());
}

void BoardTest::prunesWithoutChangingTheSessions()
{
    Rules rules;
    rules.keepEvents = 24h;
    Script s(u"s1"_s);
    Script open(u"s2"_s);
    TestBoard board(rules);
    Event titled = s.turn(kNoon + 1min);
    titled.title = u"Add a cart"_s;
    titled.titleSource = TitleSource::Prompt;
    board.setTime(kNoon + 25h);
    board->apply({s.start(kNoon), titled, s.ask(kNoon + 2min, u"Which one?"_s),
                  s.summary(kNoon + 3min, u"Adding a cart"_s), s.turn(kNoon + 20h),
                  s.ask(kNoon + 21h, u"And now?"_s), open.ask(kNoon, u"Still?"_s)});
    const QList<Session> before = board->sessions(true);
    while (board->prune()) {
    }
    QCOMPARE(board.store().eventCount(), 2);
    const auto same = [&before](const QList<Session> &after) {
        for (qsizetype i = 0; i < before.size(); ++i) {
            Session a = before.at(i);
            Session b = after.at(i);
            a.times = b.times = {}; // only as far back as the log goes
            if (a.toJson() != b.toJson())
                return false;
        }
        return before.size() == after.size();
    };
    QVERIFY(same(board->sessions(true)));
    const SessionHistory history = board->history(s.key(), {}, 100);
    QVERIFY(history.startIsCut);
    QCOMPARE(history.page.entries.size(), 3); // it was stuck before it asked
    QVERIFY(history.page.logStart == kNoon + 1h);
    const QByteArray whole = everything(board);
    board.reopen();
    QVERIFY(same(board->sessions(true)));
    QCOMPARE(everything(board), whole);
    // A late event goes on from what the deleted ones left.
    board->apply({s.tool(kNoon + 19h)});
    QCOMPARE(board->session(s.key()).title, u"Add a cart"_s);
    QCOMPARE(board->session(s.key()).needs->message, u"And now?"_s);
    QVERIFY(board->session(s.key()).startedAt == kNoon);
}

// M25: also when the log has only the agent's own prompts left, and when one of mine comes late.
void BoardTest::keepsMyLastPromptWithoutTheLog()
{
    Rules rules;
    rules.keepEvents = 24h;
    Script s(u"s1"_s);
    Script unasked(u"s2"_s); // never by me
    const auto own = [](Script &script, Time time) {
        Event turn = script.turn(time);
        turn.isOwnPrompt = true;
        return turn;
    };
    TestBoard board(rules);
    board.setTime(kNoon + 25h);
    board->apply({s.start(kNoon), s.turn(kNoon + 1min), own(s, kNoon + 2min), own(s, kNoon + 20h),
                  unasked.start(kNoon), own(unasked, kNoon + 1min)});
    while (board->prune()) {
    }
    QCOMPARE(board.store().eventCount(), 1);
    board.reopen();
    QCOMPARE(board->session(s.key()).myPromptAt, kNoon + 1min);
    QCOMPARE(board->session(s.key()).lastPromptAt, kNoon + 20h);
    QCOMPARE(board->session(unasked.key()).myPromptAt, kNoTime);

    Event report = s.turn(kNoon + 19h);
    report.forReport = true;
    board->apply({s.turn(kNoon + 18h)});
    board->apply({report, own(s, kNoon + 18h + 1min)});
    QCOMPARE(board->session(s.key()).myPromptAt, kNoon + 18h);
    // An older one that comes later still changes nothing.
    board->apply({s.turn(kNoon + 17h)});
    QCOMPARE(board->session(s.key()).myPromptAt, kNoon + 18h);
    QCOMPARE(board->session(s.key()).lastPromptAt, kNoon + 20h);
}

void BoardTest::ignoresWhatIsOlderThanTheLog()
{
    Rules rules;
    rules.keepEvents = 24h;
    Script s(u"s1"_s);
    Script other(u"s2"_s);
    TestBoard board(rules);
    const Event first = s.start(kNoon);
    board->apply({first, s.turn(kNoon + 5h)});
    board.setTime(kNoon + 25h);
    board->prune();
    const QByteArray before = everything(board);
    board->apply({first, s.end(kNoon + 1min), other.turn(kNoon + 1min)});
    QCOMPARE(everything(board), before);
    QCOMPARE(board->sessions(true).size(), 1);
}

void BoardTest::prunesInSteps()
{
    Rules rules;
    rules.keepEvents = 24h;
    TestBoard board(rules);
    QList<Event> events;
    for (int i = 0; i < 50; ++i)
        events.append(Script(u"s%1"_s.arg(i)).turn(kNoon));
    board->apply(events);
    QVERIFY(!board->prune());
    board.setTime(kNoon + 25h);
    QVERIFY(board->prune());
    QVERIFY(board.store().eventCount() > 0);
    while (board->prune()) {
    }
    QCOMPARE(board.store().eventCount(), 0);
    QCOMPARE(board->sessions(true).size(), 50);
}

void BoardTest::keepsTheLogForever()
{
    Rules rules;
    rules.keepEvents = 0h;
    TestBoard board(rules);
    board->apply({Script(u"s1"_s).turn(kNoon)});
    board.setTime(kNoon + std::chrono::days(1000));
    QVERIFY(!board->prune());
    QCOMPARE(board.store().eventCount(), 1);
}

void BoardTest::keepsNotices()
{
    TestBoard board;
    QSignalSpy added(&*board, &Board::noticeAdded);
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.time = kNoon;
    notice.sessionId = u"claude:s1"_s;
    notice.question = u"Which one?"_s;
    notice = board->addNotice(notice);
    QCOMPARE(added.count(), 1);
    QCOMPARE(board->newestNoticeId(), notice.id);
    QCOMPARE(board->noticesAfter(0), QList{notice});
    board.setTime(kNoon + 1h + 1s); // too old to be news
    QVERIFY(board->noticesAfter(0).isEmpty());
}

QTEST_GUILESS_MAIN(BoardTest)
#include "tst_board.moc"
