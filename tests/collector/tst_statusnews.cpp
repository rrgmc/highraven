#include "ForgeRig.h"

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

// The notices about how a session's work stands.
class StatusNewsTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void tellsThatAllIsMergedOnce();
    void anOfferToArchiveIsNoNews();
    void waitsForTheTurnToEnd();
    void waitsForAllOfThem();
    void holdsForAWhile();
    void isSilentOfAMergeFromBeforeTheEnd_data();
    void isSilentOfAMergeFromBeforeTheEnd();
    void tellsOfAMergeAfterTheEnd();
    void tellsOfATagThatPassed();
    void isSilentOfATagThatPassedBeforeTheEnd();
    void tellsOfATagThatPassesAfterTheEnd();
    void tellsOfAPushWhenAsked();
    void looksAgainAfterAPush();
    void tellsOfAConflict();
    void tellsNothingOfATroubleMendedAtWork();
    void tellsOfATroubleLeftOnce();
    void tellsOfAFailureOnlyOnce();
    void tellsOfWorkWithoutAPull();
    void tellsOfWorkLeftByAnEndedSession();
    void isSilentAtAFirstSight();
    void isSilentWhenTurnedOnLater();
    void tellsWhatChangedInAShortQuietSpell();
    void isSilentAfterALongQuietSpell();
    void isSilentForArchivedSessions();

private:
    // It made a pull request for "fix-login", whose check runs, and stopped.
    void makeAPull(Script &script);
    // It works on the default branch, and pushed "v1.7.0", whose check runs.
    void makeATag(Script &script);
    void end(Script &script);
    void merge(int number = 12);
    // A minute at a time, as the collector ticks.
    void pass(std::chrono::minutes time);
    QStringList kinds() const;
    using Status = SessionStatus::Kind;
    using Work = WorkStatus::Kind;
    Status status(const Script &script) const;
    Work work(const Script &script) const; // Unknown for none

    std::unique_ptr<ForgeRig> m_rig;
};

void StatusNewsTest::init()
{
    m_rig = std::make_unique<ForgeRig>();
}

void StatusNewsTest::makeAPull(Script &script)
{
    m_rig->work(script, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->pass(1s);
    end(script);
    m_rig->board->tick();
    m_rig->pass(1s);
}

void StatusNewsTest::makeATag(Script &script)
{
    m_rig->shop().tags.insert(u"v1.7.0"_s, kNextSha);
    m_rig->shop().commits.insert(kNextSha,
                                 {FakeGitHub::running(u"release"_s, m_rig->board.time())});
    m_rig->work(script, {ForgeRig::repo(kShop, u"main"_s, kMainSha)});
    m_rig->pushBranch(script, u"main"_s, kNextSha.first(7));
    m_rig->push(script, {{kShop, u"v1.7.0"_s}});
    pass(2min);
}

void StatusNewsTest::end(Script &script)
{
    m_rig->board->apply({script.turnEnd(m_rig->board.time())});
}

void StatusNewsTest::merge(int number)
{
    m_rig->shop().pulls[number].state = u"MERGED"_s;
}

void StatusNewsTest::pass(std::chrono::minutes time)
{
    for (auto passed = 0min; passed < time; passed += 1min) {
        m_rig->itemsAfter(1min);
        m_rig->board->tick();
    }
}

StatusNewsTest::Status StatusNewsTest::status(const Script &script) const
{
    return m_rig->board->session(script.key()).status.kind;
}

StatusNewsTest::Work StatusNewsTest::work(const Script &script) const
{
    return m_rig->board->session(script.key()).work.value_or(WorkStatus()).kind;
}

QStringList StatusNewsTest::kinds() const
{
    QStringList kinds;
    const QList<Notice> notices = m_rig->board->noticesAfter(0);
    for (const Notice &notice : notices)
        kinds.append(notice.kind);
    return kinds;
}

void StatusNewsTest::anOfferToArchiveIsNoNews()
{
    Script s(u"s1"_s);
    makeAPull(s);
    merge();
    Event offer = s.turnEnd(m_rig->board.time());
    offer.offersArchive = true;
    m_rig->board->apply({offer});
    pass(3min);
    QCOMPARE(status(s), Status::Finished);
    QCOMPARE(kinds(), QStringList{u"all_merged"_s});

    // The same merge without the offer is no other news, nor is an offer with no merge.
    m_rig->board->apply({s.turn(m_rig->board.time())});
    pass(1min);
    end(s);
    pass(3min);
    QCOMPARE(work(s), Work::Merged);
    QCOMPARE(kinds().size(), 1);
    // Any agent can make one.
    Script other(u"s2"_s);
    offer = other.turnEnd(m_rig->board.time());
    offer.agent = u"codex"_s;
    offer.offersArchive = true;
    m_rig->board->apply({offer});
    pass(5min);
    const Session ofCodex = m_rig->board->session(offer.sessionKey());
    QCOMPARE(ofCodex.agent, u"codex"_s);
    QVERIFY(ofCodex.offersArchive && !ofCodex.work);
    QCOMPARE(kinds().size(), 1);
}

void StatusNewsTest::tellsThatAllIsMergedOnce()
{
    Script s(u"s1"_s);
    makeAPull(s);
    merge();
    pass(3min);
    const QList<Notice> notices = m_rig->board->noticesAfter(0);
    QCOMPARE(notices.size(), 1);
    QCOMPARE(notices.first().kind, u"all_merged"_s);
    QCOMPARE(notices.first().sessionId, s.key());
    QCOMPARE(notices.first().status.kind, Work::Merged);
    QCOMPARE(notices.first().status.pull, kFixUrl);
    QVERIFY(!notices.first().waitEventId.isEmpty());
    const Activity entry = m_rig->board->history(s.key(), {}, 10).page.entries.first();
    QCOMPARE(entry.kind, ActivityKind::Notice);
    QCOMPARE(entry.detail, u"all_merged"_s);
    QCOMPARE(entry.status.pull, kFixUrl);

    m_rig->reopen();
    pass(5min);
    QCOMPARE(kinds().size(), 1);

    // Another turn about the same work is no other end of it.
    m_rig->board->apply({s.turn(m_rig->board.time())});
    pass(2min);
    end(s);
    pass(3min);
    QCOMPARE(kinds().size(), 1);

    // Another pull request is.
    FakeGitHub::Pull second = m_rig->shop().pulls[12];
    second.state = u"OPEN"_s;
    second.headBranch = u"more"_s;
    second.headSha = kNextSha;
    m_rig->shop().pulls.insert(13, second);
    m_rig->shop().commits[kNextSha] = {FakeGitHub::running(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"more"_s, kNextSha)});
    m_rig->link(s, {kFixUrl});
    pass(1min);
    end(s);
    merge(13);
    pass(3min);
    QCOMPARE(kinds(), (QStringList{u"all_merged"_s, u"all_merged"_s}));
}

void StatusNewsTest::waitsForTheTurnToEnd()
{
    Script s(u"s1"_s);
    makeAPull(s);
    m_rig->board->apply({s.turn(m_rig->board.time())});
    merge();
    pass(5min);
    QCOMPARE(kinds(), QStringList());
    m_rig->board->apply({s.question(m_rig->board.time(), u"Shall I go on?"_s)});
    pass(5min);
    QCOMPARE(kinds(), QStringList{u"needs_input"_s});
    m_rig->board->apply({s.turn(m_rig->board.time())});
    m_rig->pass(1s);
    end(s);
    pass(3min);
    QCOMPARE(kinds(), (QStringList{u"needs_input"_s, u"all_merged"_s}));
}

void StatusNewsTest::waitsForAllOfThem()
{
    Script s(u"s1"_s);
    FakeGitHub::Pull second = m_rig->shop().pulls[12];
    second.headBranch = u"more"_s;
    m_rig->shop().pulls.insert(13, second);
    makeAPull(s);
    m_rig->link(s, {u"https://github.com/example/shop/pull/13"_s});
    end(s);
    merge();
    pass(5min);
    QCOMPARE(kinds(), QStringList());
    merge(13);
    pass(3min);
    QCOMPARE(kinds(), QStringList{u"all_merged"_s});
}

void StatusNewsTest::holdsForAWhile()
{
    Script s(u"s1"_s);
    makeAPull(s);
    merge();
    m_rig->itemsAfter(1min);
    m_rig->board->tick();
    QCOMPARE(work(s), Work::Merged);
    QCOMPARE(kinds(), QStringList());
    m_rig->pass(14s);
    m_rig->board->tick();
    QCOMPARE(kinds(), QStringList());
    m_rig->pass(1s);
    m_rig->board->tick();
    QCOMPARE(kinds(), QStringList{u"all_merged"_s});
}

void StatusNewsTest::isSilentOfAMergeFromBeforeTheEnd_data()
{
    QTest::addColumn<bool>("isTimeKnown");  // to the forge
    QTest::addColumn<bool>("isFoundLater"); // by a poll after the end
    QTest::newRow("found before") << true << false;
    QTest::newRow("found after") << true << true;
    QTest::newRow("at a time that is not known") << false << false;
}

// It asked whether to archive it, which hid that all is merged, and I did.
void StatusNewsTest::isSilentOfAMergeFromBeforeTheEnd()
{
    QFETCH(bool, isTimeKnown);
    QFETCH(bool, isFoundLater);
    Script s(u"s1"_s);
    makeAPull(s);
    merge();
    if (isTimeKnown)
        m_rig->shop().pulls[12].mergedAt = m_rig->board.time();
    m_rig->pass(1s);
    m_rig->board->apply({s.questionMeanwhile(m_rig->board.time(), u"Archive this session?"_s)});
    if (!isFoundLater)
        pass(3min);
    const QStringList before = kinds();
    m_rig->pass(1s);
    m_rig->board->apply({s.event(EventType::SessionEnd, m_rig->board.time())});
    pass(5min);
    QCOMPARE(work(s), Work::Merged);
    QCOMPARE(kinds(), before);
    // Nor when it comes back, or after a restart.
    m_rig->reopen();
    m_rig->board->apply({s.turn(m_rig->board.time())});
    m_rig->pass(1s);
    end(s);
    pass(3min);
    QCOMPARE(work(s), Work::Merged);
    QCOMPARE(kinds(), before);
}

// Such as one that a merge queue still had.
void StatusNewsTest::tellsOfAMergeAfterTheEnd()
{
    Script s(u"s1"_s);
    makeAPull(s);
    m_rig->board->apply({s.event(EventType::SessionEnd, m_rig->board.time())});
    pass(2min);
    merge();
    m_rig->shop().pulls[12].mergedAt = m_rig->board.time();
    pass(4min);
    QCOMPARE(kinds(), QStringList{u"all_merged"_s});
}

// As after a release that was merged on this computer.
void StatusNewsTest::tellsOfATagThatPassed()
{
    Script s(u"s1"_s);
    makeATag(s);
    end(s);
    pass(2min);
    QCOMPARE(work(s), Work::Unknown);
    m_rig->shop().commits[kNextSha] = {FakeGitHub::passed(u"release"_s)};
    pass(3min);
    QCOMPARE(work(s), Work::TagPassed);
    QCOMPARE(kinds(), QStringList{u"tag_passed"_s});
    QCOMPARE(m_rig->board->noticesAfter(0).first().status.tag, u"v1.7.0"_s);
    // Only once, also when the session comes back to it.
    m_rig->board->apply({s.turn(m_rig->board.time())});
    pass(1min);
    end(s);
    pass(3min);
    QCOMPARE(work(s), Work::TagPassed);
    QCOMPARE(kinds().size(), 1);
}

void StatusNewsTest::isSilentOfATagThatPassedBeforeTheEnd()
{
    Script s(u"s1"_s);
    makeATag(s);
    m_rig->shop().commits[kNextSha] = {FakeGitHub::passed(u"release"_s)};
    pass(2min);
    end(s);
    m_rig->board->tick();
    m_rig->pass(5s);
    m_rig->board->apply({s.event(EventType::SessionEnd, m_rig->board.time())});
    pass(3min);
    QCOMPARE(work(s), Work::TagPassed);
    QCOMPARE(kinds(), QStringList());
}

void StatusNewsTest::tellsOfATagThatPassesAfterTheEnd()
{
    Script s(u"s1"_s);
    makeATag(s);
    m_rig->board->apply({s.event(EventType::SessionEnd, m_rig->board.time())});
    pass(2min);
    QCOMPARE(kinds(), QStringList());
    m_rig->shop().commits[kNextSha] = {FakeGitHub::passed(u"release"_s)};
    pass(3min);
    QCOMPARE(kinds(), QStringList{u"tag_passed"_s});
}

void StatusNewsTest::tellsOfAPushWhenAsked()
{
    for (const bool isOn : {false, true}) {
        m_rig->notices.pushed = isOn;
        m_rig->startOver();
        Script s(u"s1"_s);
        m_rig->work(s, {ForgeRig::repo(kShop, u"main"_s, kMainSha)});
        m_rig->poll();
        m_rig->pushBranch(s, u"cart"_s, kNextSha.first(7));
        end(s);
        pass(2min);
        QCOMPARE(work(s), Work::Unknown); // not the default one
        m_rig->board->apply({s.turn(m_rig->board.time())});
        m_rig->pushBranch(s, u"main"_s, kMainSha.first(7));
        end(s);
        pass(2min);
        QCOMPARE(work(s), Work::Pushed);
        QCOMPARE(kinds(), isOn ? QStringList{u"pushed"_s} : QStringList());
    }
}

// A commit that the forge did not have before the push, in a worktree that is still there.
void StatusNewsTest::looksAgainAfterAPush()
{
    Script s(u"s1"_s);
    Repo tree = ForgeRig::repo(kShop, u"cart"_s, kMainSha);
    tree.isWorktree = true;
    m_rig->work(s, {tree});
    m_rig->poll();
    Event commit = s.tool(m_rig->board.time());
    tree.headSha = kNextSha;
    commit.repos = QList<Repo>{tree};
    m_rig->board->apply({commit});
    pass(1min);
    m_rig->shop().commits.insert(kNextSha, {FakeGitHub::passed(u"test"_s)});
    m_rig->pushBranch(s, u"main"_s, u"1234567"_s);
    end(s);
    pass(1min);
    QCOMPARE(work(s), Work::Pushed);
}

void StatusNewsTest::tellsOfAConflict()
{
    Script s(u"s1"_s);
    makeAPull(s);
    m_rig->shop().pulls[12].mergeable = u"CONFLICTING"_s;
    pass(3min);
    QCOMPARE(kinds(), QStringList{u"pr_blocked"_s});
    QCOMPARE(m_rig->board->noticesAfter(0).first().status.reason, WorkStatus::Reason::Conflict);
    // Not again for the same commit, but for the next one.
    m_rig->shop().pulls[12].mergeable = u"MERGEABLE"_s;
    pass(5min);
    m_rig->shop().pulls[12].mergeable = u"CONFLICTING"_s;
    pass(5min);
    QCOMPARE(kinds(), QStringList{u"pr_blocked"_s});
    m_rig->shop().pulls[12].headSha = kNextSha;
    pass(8min);
    QCOMPARE(kinds().size(), 2);
}

// M20: while the session works on its conflict, my acting would cross it.
void StatusNewsTest::tellsNothingOfATroubleMendedAtWork()
{
    Script s(u"s1"_s);
    makeAPull(s);
    m_rig->board->apply({s.turn(m_rig->board.time())});
    m_rig->shop().pulls[12].mergeable = u"CONFLICTING"_s;
    pass(5min);
    Session session = m_rig->board->session(s.key());
    QCOMPARE(session.status.kind, Status::Working);
    QCOMPARE(session.work->kind, Work::PullBlocked);
    QCOMPARE(kinds(), QStringList());
    // It mends it, pushes, and stops while the checks run.
    m_rig->shop().pulls[12].mergeable = u"MERGEABLE"_s;
    m_rig->shop().pulls[12].headSha = kNextSha;
    m_rig->shop().commits[kNextSha] = {FakeGitHub::running(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kNextSha)});
    end(s);
    pass(5min);
    QCOMPARE(work(s), Work::Unknown);
    QCOMPARE(kinds(), QStringList());
}

// Told once, 15 s after it was left, and not again after a restart.
void StatusNewsTest::tellsOfATroubleLeftOnce()
{
    Script s(u"s1"_s);
    makeAPull(s);
    m_rig->board->apply({s.turn(m_rig->board.time())});
    m_rig->shop().pulls[12].mergeable = u"CONFLICTING"_s;
    pass(2min);
    QCOMPARE(kinds(), QStringList());
    end(s);
    const Time stopped = m_rig->board.time();
    const auto at = [&](std::chrono::milliseconds after) {
        m_rig->board.setTime(stopped + after);
        m_rig->board->tick();
        return m_rig->board->session(s.key()).work->isLeft;
    };
    QVERIFY(!at(59s));
    QVERIFY(at(60s));
    QVERIFY(at(74s));
    QCOMPARE(kinds(), QStringList());
    at(75s);
    QCOMPARE(kinds(), QStringList{u"pr_blocked"_s});
    QCOMPARE(m_rig->board->noticesAfter(0).first().status.reason, WorkStatus::Reason::Conflict);
    m_rig->reopen();
    pass(5min);
    QCOMPARE(kinds(), QStringList{u"pr_blocked"_s});
}

void StatusNewsTest::tellsOfAFailureOnlyOnce()
{
    m_rig->notices.ciFailed = true;
    m_rig->reopen();
    Script s(u"s1"_s);
    makeAPull(s);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    pass(5min);
    QCOMPARE(kinds(), QStringList{u"ci_failed"_s});
}

void StatusNewsTest::tellsOfWorkWithoutAPull()
{
    m_rig->notices.notLanded = true;
    m_rig->reopen();
    Script s(u"s1"_s);
    m_rig->shop().commits[kNextSha] = {FakeGitHub::passed(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"new"_s, kMainSha)});
    end(s);
    pass(40min);
    QCOMPARE(kinds(), QStringList()); // the branch is as it was made
    m_rig->work(s, {ForgeRig::repo(kShop, u"new"_s, kNextSha)});
    end(s);
    // It rests for 30 minutes first, and is told of as soon as it is left.
    pass(29min);
    QCOMPARE(kinds(), QStringList());
    QCOMPARE(work(s), Work::Unknown);
    pass(3min);
    QCOMPARE(work(s), Work::NotLanded);
    QCOMPARE(kinds(), QStringList{u"not_landed"_s});
    m_rig->reopen();
    pass(35min);
    QCOMPARE(kinds(), QStringList{u"not_landed"_s});
}

// It is left at once, as nothing goes on with the work, and the notice 30 minutes later.
void StatusNewsTest::tellsOfWorkLeftByAnEndedSession()
{
    m_rig->notices.notLanded = true;
    m_rig->reopen();
    m_rig->board->tick(); // what is there when the kind is turned on is not told
    Script s(u"s1"_s);
    m_rig->shop().commits[kNextSha] = {FakeGitHub::passed(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"new"_s, kMainSha)});
    m_rig->work(s, {ForgeRig::repo(kShop, u"new"_s, kNextSha)});
    end(s);
    m_rig->board->apply({s.end(m_rig->board.time())});
    pass(2min);
    QCOMPARE(work(s), Work::NotLanded);
    pass(25min);
    QCOMPARE(kinds(), QStringList());
    pass(8min);
    QCOMPARE(kinds(), QStringList{u"not_landed"_s});
}

// Such as after a token was added: what happened long ago is no news.
void StatusNewsTest::isSilentAtAFirstSight()
{
    Script s(u"s1"_s);
    merge();
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    end(s);
    m_rig->pass(2h);
    pass(5min);
    QCOMPARE(work(s), Work::Merged);
    QCOMPARE(kinds(), QStringList());
}

void StatusNewsTest::isSilentWhenTurnedOnLater()
{
    Script s(u"s1"_s);
    makeAPull(s);
    merge();
    m_rig->itemsAfter(1min);
    m_rig->notices.allMerged = false;
    m_rig->reopen();
    pass(3min);
    m_rig->notices.allMerged = true;
    m_rig->reopen();
    pass(5min);
    QCOMPARE(kinds(), QStringList());
}

// Of a secondary that nobody followed for a while: the rules are those of a collector that was off.
void StatusNewsTest::tellsWhatChangedInAShortQuietSpell()
{
    Script s(u"s1"_s);
    makeAPull(s);
    m_rig->poller->setQuiet(true);
    merge();
    pass(10min);
    QCOMPARE(kinds(), QStringList());
    m_rig->poller->setQuiet(false);
    pass(3min);
    QCOMPARE(kinds(), QStringList{u"all_merged"_s});
}

void StatusNewsTest::isSilentAfterALongQuietSpell()
{
    Script s(u"s1"_s);
    makeAPull(s);
    m_rig->poller->setQuiet(true);
    merge();
    m_rig->pass(2h);
    pass(1min);
    m_rig->poller->setQuiet(false);
    pass(5min);
    QCOMPARE(work(s), Work::Merged);
    QCOMPARE(kinds(), QStringList());
}

void StatusNewsTest::isSilentForArchivedSessions()
{
    Script s(u"s1"_s);
    makeAPull(s);
    merge();
    m_rig->itemsAfter(1min);
    m_rig->board->setArchived(s.key(), true);
    pass(5min);
    QCOMPARE(kinds(), QStringList());
}

QTEST_GUILESS_MAIN(StatusNewsTest)
#include "tst_statusnews.moc"
