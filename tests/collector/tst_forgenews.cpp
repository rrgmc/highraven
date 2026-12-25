#include "ForgeRig.h"

#include <QRegularExpression>
#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

// The notices that the forges set off, and the end of the waits on CI.
class ForgeNewsTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void tellsOfAFailureOnce();
    void tellsNothingThatIsNotKept();
    void tellsOfAMergeOnce();
    void tellsOfACommitWithoutAPull();
    void leavesOutTheDefaultBranch();
    void isSilentByDefault();
    void isSilentAtAFirstSight();
    void isSilentAfterALongTimeWithoutAPoll();
    void comparesAcrossARestart();
    void tellsWhatChangedInAShortQuietSpell();
    void isSilentAfterALongQuietSpell();
    void isSilentForStaleAndArchivedSessions();
    void tellsEachSession();
    void endsAWait_data();
    void endsAWait();
    void endsAWaitOnWhatMergedBefore();
    void keepsAWaitOnAnOlderFailure();
    void looksAgainAtASettledPull();
    void pollsWhatASessionWaitsOn();
    void endsAWaitOnItsOnlyPull();
    void keepsAWaitOnARun();
    void tellsOfAFailedRelease();
    void keepsAWaitOnOneOfTwo();
    void readsItsSwitches();

private:
    QStringList kinds() const;
    QString lastReason(const Script &script);

    std::unique_ptr<ForgeRig> m_rig;
};

void ForgeNewsTest::init()
{
    m_rig = std::make_unique<ForgeRig>();
    m_rig->notices = {.ciFailed = true, .prMerged = true};
    m_rig->startOver();
}

QStringList ForgeNewsTest::kinds() const
{
    QStringList kinds;
    const QList<Notice> notices = m_rig->board->noticesAfter(0);
    for (const Notice &notice : notices)
        kinds.append(notice.kind);
    return kinds;
}

QString ForgeNewsTest::lastReason(const Script &script)
{
    // Of the session itself: what the collector told of it is there too.
    const SessionHistory history = m_rig->board->history(script.key(), {}, 10);
    for (const auto &entry : history.page.entries) {
        if (entry.kind != ActivityKind::Notice)
            return entry.detail;
    }
    return {};
}

void ForgeNewsTest::tellsOfAFailureOnce()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    QCOMPARE(kinds(), QStringList());

    // As soon as one fails, though the other still runs.
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"lint"_s),
                                      FakeGitHub::running(u"test"_s)};
    m_rig->itemsAfter(1min);
    const QList<Notice> notices = m_rig->board->noticesAfter(0);
    QCOMPARE(notices.size(), 1);
    QCOMPARE(notices.first().kind, u"ci_failed"_s);
    QCOMPARE(notices.first().sessionId, s.key());
    QCOMPARE(notices.first().project, u"example/shop"_s);
    QCOMPARE(notices.first().machine, u"laptop"_s);
    QCOMPARE(notices.first().time, m_rig->board.time());
    QCOMPARE(notices.first().waitEventId, u"ci_failed:github.com/example/shop@"_s + kFixSha);

    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"lint"_s), FakeGitHub::failed(u"test"_s)};
    m_rig->itemsAfter(1min);
    // Run again: passed, and then failed once more.
    m_rig->shop().commits[kFixSha] = {FakeGitHub::running(u"test"_s)};
    m_rig->itemsAfter(5min);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->itemsAfter(1min);
    QCOMPARE(kinds(), QStringList{u"ci_failed"_s});

    // Another commit is another matter.
    m_rig->shop().pulls[12].headSha = kNextSha;
    m_rig->shop().commits[kNextSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->itemsAfter(5min);
    QCOMPARE(kinds().size(), 2);
}

// The first of two is stored when the second one fails, and goes with it.
void ForgeNewsTest::tellsNothingThatIsNotKept()
{
    Script one(u"s1"_s);
    Script two(u"s2"_s);
    m_rig->work(one, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->work(two, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->board.run(u"CREATE TRIGGER broken BEFORE INSERT ON notices "
                      "WHEN (SELECT COUNT(*) FROM notices) > 0 "
                      "BEGIN SELECT RAISE(ABORT, 'broken'); END"_s);
    QSignalSpy added(&*m_rig->board, &Board::noticeAdded);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^cannot keep what the forges said"_s));
    m_rig->itemsAfter(1min);
    QCOMPARE(added.size(), 0);
    QCOMPARE(kinds(), QStringList());
    m_rig->board.run(u"DROP TRIGGER broken"_s);
    m_rig->itemsAfter(1min);
    QCOMPARE(added.size(), 2);
    QCOMPARE(kinds(), (QStringList{u"ci_failed"_s, u"ci_failed"_s}));
}

void ForgeNewsTest::tellsOfAMergeOnce()
{
    Script s(u"s1"_s);
    m_rig->work(s, {});
    m_rig->link(s, {kFixUrl});
    m_rig->poll();
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    m_rig->itemsAfter(1min);
    QCOMPARE(kinds(), QStringList{u"pr_merged"_s});
    QCOMPARE(m_rig->board->noticesAfter(0).first().waitEventId,
             u"pr_merged:github.com/example/shop#12"_s);
    m_rig->itemsAfter(5min);
    QCOMPARE(kinds(), QStringList{u"pr_merged"_s});
}

void ForgeNewsTest::tellsOfACommitWithoutAPull()
{
    Script s(u"s1"_s);
    m_rig->shop().commits[kNextSha] = {FakeGitHub::running(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"new"_s, kNextSha)});
    m_rig->poll();
    m_rig->shop().commits[kNextSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->itemsAfter(1min);
    QCOMPARE(kinds(), QStringList{u"ci_failed"_s});
    // The same commit, now in a pull request, says nothing new.
    m_rig->shop().pulls[12].headBranch = u"new"_s;
    m_rig->shop().pulls[12].headSha = kNextSha;
    m_rig->itemsAfter(5min);
    m_rig->itemsAfter(5min);
    QCOMPARE(m_rig->forge(s).first().pulls.size(), 1);
    QCOMPARE(kinds(), QStringList{u"ci_failed"_s});
}

void ForgeNewsTest::leavesOutTheDefaultBranch()
{
    Script s(u"s1"_s);
    m_rig->shop().commits[kMainSha] = {FakeGitHub::running(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"main"_s, kMainSha)});
    m_rig->poll();
    m_rig->shop().commits[kMainSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->itemsAfter(1min);
    QCOMPARE(m_rig->forge(s).first().commit->checks->state, u"failed"_s);
    QCOMPARE(kinds(), QStringList());
}

void ForgeNewsTest::isSilentByDefault()
{
    Script s(u"s1"_s);
    m_rig->notices = {};
    m_rig->reopen();
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->itemsAfter(1min);
    // Turning them on tells nothing of what is already so.
    m_rig->notices = {.ciFailed = true, .prMerged = true};
    m_rig->reopen();
    m_rig->itemsAfter(5min);
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    m_rig->itemsAfter(5min);
    QCOMPARE(kinds(), QStringList{u"pr_merged"_s});
}

void ForgeNewsTest::isSilentAtAFirstSight()
{
    Script s(u"s1"_s);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    FakeGitHub::Pull merged = m_rig->shop().pulls[12];
    merged.state = u"MERGED"_s;
    m_rig->shop().pulls.insert(3, merged);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->link(s, {u"https://github.com/example/shop/pull/3"_s});
    m_rig->poll();
    m_rig->itemsAfter(5min);
    QCOMPARE(m_rig->forge(s).first().pulls.size(), 2);
    QCOMPARE(kinds(), QStringList());
}

void ForgeNewsTest::isSilentAfterALongTimeWithoutAPoll()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->itemsAfter(31min);
    QVERIFY(hasFailingChecks(m_rig->forge(s)));
    QCOMPARE(kinds(), QStringList());
}

void ForgeNewsTest::comparesAcrossARestart()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->reopen();
    m_rig->itemsAfter(10min);
    QCOMPARE(kinds(), QStringList{u"ci_failed"_s});
    m_rig->shop().commits[kFixSha] = {FakeGitHub::passed(u"test"_s)};
    m_rig->itemsAfter(5min);
    m_rig->reopen();
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->itemsAfter(5min);
    QCOMPARE(kinds(), QStringList{u"ci_failed"_s}); // told before
}

// Of a secondary that nobody followed for a while: the rules are those of a collector that was off.
void ForgeNewsTest::tellsWhatChangedInAShortQuietSpell()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->poller->setQuiet(true);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    // A merged one that it never saw.
    FakeGitHub::Pull merged = m_rig->shop().pulls[12];
    merged.state = u"MERGED"_s;
    m_rig->shop().pulls.insert(3, merged);
    m_rig->link(s, {u"https://github.com/example/shop/pull/3"_s});
    m_rig->itemsAfter(10min);
    QVERIFY(!hasFailingChecks(m_rig->forge(s)));
    QCOMPARE(kinds(), QStringList());

    // A change of what it knew from under 30 minutes ago is told, and only that.
    m_rig->poller->setQuiet(false);
    m_rig->poll();
    QVERIFY(hasFailingChecks(m_rig->forge(s)));
    QCOMPARE(m_rig->forge(s).first().pulls.size(), 2);
    QCOMPARE(kinds(), QStringList{u"ci_failed"_s});
}

void ForgeNewsTest::isSilentAfterALongQuietSpell()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->link(s, {kFixUrl});
    m_rig->poll();
    m_rig->poller->setQuiet(true);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->itemsAfter(1h);
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    m_rig->itemsAfter(1h);
    m_rig->board->apply({s.turn(m_rig->board.time())}); // the session goes on meanwhile
    m_rig->poller->setQuiet(false);
    m_rig->poll();
    QCOMPARE(m_rig->forge(s).first().pulls.first().state, u"merged"_s);
    QCOMPARE(kinds(), QStringList());
}

void ForgeNewsTest::isSilentForStaleAndArchivedSessions()
{
    Script stale(u"s1"_s);
    Script archived(u"s2"_s);
    m_rig->work(stale, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->pass(12h);
    m_rig->work(archived, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->board->setArchived(archived.key(), true);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->itemsAfter(1min);
    QVERIFY(m_rig->board->session(stale.key()).stale);
    QVERIFY(hasFailingChecks(m_rig->forge(stale)));
    QCOMPARE(kinds(), QStringList());
}

void ForgeNewsTest::tellsEachSession()
{
    Script one(u"s1"_s);
    Script two(u"s2"_s);
    m_rig->work(one, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->work(two, {});
    m_rig->link(two, {kFixUrl});
    m_rig->poll();
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    m_rig->itemsAfter(1min);
    QSet<QString> told;
    const QList<Notice> notices = m_rig->board->noticesAfter(0);
    for (const Notice &notice : notices)
        told.insert(notice.sessionId);
    QCOMPARE(notices.size(), 2);
    QCOMPARE(told, (QSet<QString>{one.key(), two.key()}));
}

void ForgeNewsTest::endsAWait_data()
{
    QTest::addColumn<QString>("state");
    QTest::addColumn<bool>("fails");
    QTest::addColumn<QString>("mergeable");
    QTest::addColumn<QString>("review");
    QTest::addColumn<QString>("reason");
    const QString can = u"MERGEABLE"_s;
    QTest::newRow("merged") << u"MERGED"_s << false << can << QString() << u"merged"_s;
    QTest::newRow("closed") << u"CLOSED"_s << false << can << QString() << u"closed"_s;
    QTest::newRow("a failed check") << u"OPEN"_s << true << can << QString() << u"failed"_s;
    // M20: nothing that the session armed moves it then.
    QTest::newRow("a conflict") << u"OPEN"_s << false << u"CONFLICTING"_s << QString()
                                << u"conflict"_s;
    QTest::newRow("changes requested")
        << u"OPEN"_s << false << can << u"CHANGES_REQUESTED"_s << u"changes_requested"_s;
    QTest::newRow("still going") << u"OPEN"_s << false << can << QString() << QString();
}

void ForgeNewsTest::endsAWait()
{
    QFETCH(const QString, state);
    QFETCH(const bool, fails);
    QFETCH(const QString, mergeable);
    QFETCH(const QString, review);
    QFETCH(const QString, reason);
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->pass(10s);
    m_rig->board->apply({s.turnEnd(m_rig->board.time(), kFixUrl)});
    const Time last = m_rig->board.time();
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Background);
    m_rig->shop().pulls[12].state = state;
    if (fails)
        m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->shop().pulls[12].mergeable = mergeable;
    m_rig->shop().pulls[12].review = review;
    m_rig->itemsAfter(1min);
    const Session session = m_rig->board->session(s.key());
    QCOMPARE(session.state, reason.isEmpty() ? SessionState::Background : SessionState::Finished);
    QCOMPARE(session.waitPr, reason.isEmpty() ? kFixUrl : QString());
    QCOMPARE(session.lastEventAt, last); // it was not the session that did something
    if (!reason.isEmpty())
        QCOMPARE(lastReason(s), reason);
}

void ForgeNewsTest::endsAWaitOnWhatMergedBefore()
{
    Script s(u"s1"_s);
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    m_rig->work(s, {});
    m_rig->link(s, {kFixUrl});
    m_rig->poll();
    m_rig->pass(15s);
    m_rig->board->apply({s.turnEnd(m_rig->board.time(), kFixUrl)});
    m_rig->poll();
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Finished);
}

void ForgeNewsTest::keepsAWaitOnAnOlderFailure()
{
    Script s(u"s1"_s);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    // The session mends it, pushes, and waits.
    m_rig->pass(15s);
    m_rig->board->apply({s.turnEnd(m_rig->board.time(), kFixUrl)});
    m_rig->shop().pulls[12].headSha = kNextSha;
    m_rig->shop().commits[kNextSha] = {FakeGitHub::running(u"test"_s)};
    m_rig->poll();
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Background);
    m_rig->itemsAfter(5min);
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Background);
    m_rig->shop().commits[kNextSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->itemsAfter(1min);
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Finished);
}

void ForgeNewsTest::looksAgainAtASettledPull()
{
    Script s(u"s1"_s);
    m_rig->shop().pulls[12].state = u"CLOSED"_s;
    m_rig->work(s, {});
    m_rig->link(s, {kFixUrl});
    m_rig->poll();
    m_rig->itemsAfter(5min);
    QCOMPARE(m_rig->itemsAfter(5min), 0);
    // Opened again, and waited on.
    m_rig->shop().pulls[12].state = u"OPEN"_s;
    m_rig->board->apply({s.turnEnd(m_rig->board.time(), kFixUrl)});
    QCOMPARE(m_rig->itemsAfter(15s), 1);
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Background);
    QVERIFY(m_rig->forge(s).first().pulls.first().isOpen());
}

void ForgeNewsTest::pollsWhatASessionWaitsOn()
{
    // It never linked it, and its folder says nothing of it.
    Script s(u"s1"_s);
    m_rig->work(s, {});
    m_rig->board->apply({s.turnEnd(m_rig->board.time(), kFixUrl)});
    QCOMPARE(m_rig->itemsAfter(0s), 1);
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Background);
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    m_rig->itemsAfter(1min);
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Finished);
}

void ForgeNewsTest::endsAWaitOnItsOnlyPull()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->pass(10s);
    m_rig->board->apply({s.turnEnd(m_rig->board.time(), kWaitOnCi)});
    // The forge brought the branch up to date before it merged it.
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    m_rig->shop().pulls[12].headSha = kNextSha;
    m_rig->itemsAfter(1min);
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Finished);
}

void ForgeNewsTest::tellsOfAFailedRelease()
{
    // On the default branch, where a failure is otherwise the branch's.
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"main"_s, kMainSha)});
    m_rig->shop().tags.insert(u"v1.7.0"_s, kNextSha);
    m_rig->shop().commits.insert(kNextSha, {FakeGitHub::running(u"release"_s)});
    m_rig->push(s, {{kShop, u"v1.7.0"_s}});
    m_rig->poll();
    QCOMPARE(kinds(), QStringList());
    m_rig->shop().commits[kNextSha] = {FakeGitHub::failed(u"release"_s)};
    m_rig->itemsAfter(1min);
    const QList<Notice> notices = m_rig->board->noticesAfter(0);
    QCOMPARE(kinds(), QStringList{u"ci_failed"_s});
    QCOMPARE(notices.first().waitEventId, u"ci_failed:github.com/example/shop@"_s + kNextSha);
    QVERIFY(hasFailingChecks(m_rig->forge(s)));
}

void ForgeNewsTest::keepsAWaitOnARun()
{
    // A release's run, say, while the session's only pull request is merged.
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->pass(10s);
    m_rig->board->apply({s.turnEnd(m_rig->board.time(), kWaitOnRun)});
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    m_rig->itemsAfter(5min);
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Background);
    QCOMPARE(m_rig->board->session(s.key()).waitPr, u"run"_s);
    m_rig->pass(2h); // until its limit
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Finished);
}

void ForgeNewsTest::keepsAWaitOnOneOfTwo()
{
    Script s(u"s1"_s);
    FakeGitHub::Repository tool;
    FakeGitHub::Pull pull;
    pull.headBranch = u"fix-tool"_s;
    pull.headSha = kNextSha;
    tool.pulls.insert(3, pull);
    m_rig->github.repositories.insert(u"example/tool"_s, tool);
    m_rig->work(s,
                {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha),
                 ForgeRig::repo(u"github.com/example/tool"_s, u"fix-tool"_s, kNextSha, u"tool"_s)});
    m_rig->poll();
    m_rig->pass(10s);
    m_rig->board->apply({s.turnEnd(m_rig->board.time(), kWaitOnCi)});
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    m_rig->itemsAfter(5min);
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Background);
    m_rig->pass(2h); // until its limit
    QCOMPARE(m_rig->board->session(s.key()).state, SessionState::Finished);
}

void ForgeNewsTest::readsItsSwitches()
{
    QString error;
    auto rules = NoticeRules::fromJson(QJsonValue(QJsonValue::Undefined), error);
    QVERIFY(rules && !rules->ciFailed && !rules->prMerged);
    rules = NoticeRules::fromJson(QJsonObject{{"ci_failed"_L1, true}}, error);
    QVERIFY(rules && rules->ciFailed && !rules->prMerged);
    QVERIFY(!NoticeRules::fromJson(QJsonObject{{"ci_broken"_L1, true}}, error));
    QVERIFY2(error.contains("ci_broken"_L1), qPrintable(error));
    QVERIFY(!NoticeRules::fromJson(QJsonObject{{"pr_merged"_L1, "yes"_L1}}, error));
    QVERIFY2(error.contains("pr_merged"_L1), qPrintable(error));
    QVERIFY(!NoticeRules::fromJson(true, error));
}

QTEST_GUILESS_MAIN(ForgeNewsTest)
#include "tst_forgenews.moc"
