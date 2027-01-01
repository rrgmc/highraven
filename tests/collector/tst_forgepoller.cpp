#include "ForgeRig.h"
#include "support/Wait.h"

#include <QElapsedTimer>
#include <QRegularExpression>
#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

class ForgePollerTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void findsThePullOfABranch();
    void pollsActiveOnesOften();
    void pollsAQueuedOneOften();
    void waitsForTheFirstChecks();
    void asksForTheStepsWhileChecksGoOn();
    void pollsAtTheNextTickAfterAStop();
    void looksUpANewHeadCommitAtOnce();
    void looksUpABranchWithoutAPull();
    void findsThePullAfterTheLastOne();
    void readsTheDefaultBranchOnceADay();
    void ignoresAForksPullOnTheDefaultBranch();
    void showsWhatIsNotPushed();
    void tellsOfUnpushedCommitsOfAPull();
    void isNotUnpushedWhenTheForgeIsAhead();
    void showsLinkedPulls();
    void followsAPushedTag();
    void looksForATagUntilItIsThere();
    void keepsTheNewestTags();
    void leavesASettledPullAlone();
    void keepsWhenAPullWasMerged();
    void skipsArchivedAndEndedSessions();
    void goesOnForASessionThatIKeep();
    void stopsWhenIKeepItNoLonger();
    void asksOnceForTwoSessions();
    void asksForHundredsInTurns();
    void aFailingQuestionKeepsNobodyWaiting();
    void knowsTheTimeLeft();
    void countsTheJobsOfAnEarlierRun();
    void stopsAskingWithARefusedToken();
    void neverTriesAnotherToken();
    void waitsForTheQuota_data();
    void waitsForTheQuota();
    void asksLessWithLittleQuota();
    void showsNoAccess();
    void asksAgainAfterANetworkError();
    void asksForgesBesideEachOther();
    void takesAFewItemsOfGitLab();
    void remembersAcrossARestart();
    void forgetsWhatIsOld();
    void warnsOfPlainHttp();
    void tellsOnlyWhatChanged();
    void neverHoldsUpTheBoard();
    void stopsInTheMiddle();
    void asksNothingOfItselfForOthers();
    void takesANewTokenAtOnce();
    void asksAgainWithTheSameToken();
    void looksAgainWhereItHadNoAccess();
    void forgetsARemovedToken();
    void dropsTheAnswerOfAReplacedToken();
    void testsTokensWithoutSessions();
    void asksNothingWhileQuiet();
    void asksAtOnceWhenFollowed();

private:
    std::unique_ptr<ForgeRig> m_rig;
};

void ForgePollerTest::init()
{
    m_rig = std::make_unique<ForgeRig>();
}

void ForgePollerTest::findsThePullOfABranch()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    QVERIFY(m_rig->forge(s).isEmpty());
    m_rig->poll();
    const QList<RepoStatus> forge = m_rig->forge(s);
    QCOMPARE(forge.size(), 1);
    QCOMPARE(forge.first().dir, u"."_s);
    QCOMPARE(forge.first().repo, kShop);
    QCOMPARE(forge.first().status, QString());
    QVERIFY(!forge.first().commit);
    QCOMPARE(forge.first().pulls.size(), 1);
    const PullStatus &pull = forge.first().pulls.first();
    QCOMPARE(pull.number, 12);
    QCOMPARE(pull.url, kFixUrl);
    QCOMPARE(pull.title, u"Fix the login"_s);
    QVERIFY(pull.isOpen());
    QVERIFY(pull.checks);
    QCOMPARE(pull.checks->state, u"running"_s);
    QCOMPARE(pull.polledAt, kNoon);
}

void ForgePollerTest::pollsActiveOnesOften()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    QCOMPARE(m_rig->itemsAfter(45s), 0);
    QCOMPARE(m_rig->itemsAfter(15s), 1);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::passed(u"test"_s)};
    QCOMPARE(m_rig->itemsAfter(60s), 1);
    QCOMPARE(m_rig->forge(s).first().pulls.first().checks->state, u"passed"_s);
    QCOMPARE(m_rig->itemsAfter(60s), 0); // nothing runs any more
    QCOMPARE(m_rig->itemsAfter(3min + 45s), 0);
    QCOMPARE(m_rig->itemsAfter(15s), 1);
}

// Its own checks are over by then, and only the queue's run.
void ForgePollerTest::pollsAQueuedOneOften()
{
    Script s(u"s1"_s);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::passed(u"test"_s)};
    m_rig->shop().pulls[12].queue = 1;
    m_rig->shop().pulls[12].queueSeconds = 480;
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->board->apply({s.turnEnd(m_rig->board.time())});
    m_rig->poll();
    QCOMPARE(m_rig->itemsAfter(45s), 0);
    QCOMPARE(m_rig->itemsAfter(15s), 1);
    QCOMPARE(m_rig->forge(s).first().pulls.first().mergeQueue, 1);
    QCOMPARE(m_rig->forge(s).first().pulls.first().mergeQueueSeconds, 480);
    m_rig->shop().pulls[12].queue = 0;
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    QCOMPARE(m_rig->itemsAfter(1min), 1);
    QCOMPARE(m_rig->forge(s).first().pulls.first().state, u"merged"_s);
}

// Right after a push a forge has none yet, which does not mean that there are none.
void ForgePollerTest::waitsForTheFirstChecks()
{
    Script s(u"s1"_s);
    m_rig->shop().commits[kFixSha] = {};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->board->apply({s.turnEnd(m_rig->board.time())});
    m_rig->poll();
    const auto waits = [&] { return m_rig->forge(s).first().pulls.first().mayGetChecks(); };
    QVERIFY(waits());
    QCOMPARE(m_rig->itemsAfter(1min), 1);
    QVERIFY(waits());
    // Nothing but the time changed, and the board hears of it.
    QCOMPARE(m_rig->itemsAfter(1min), 1);
    QVERIFY(!waits());
    QCOMPARE(m_rig->itemsAfter(1min), 0); // every 5 minutes from then

    // A push begins it anew.
    m_rig->shop().commits[kNextSha] = {};
    m_rig->shop().pulls[12].headSha = kNextSha;
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kNextSha)});
    m_rig->board->apply({s.turnEnd(m_rig->board.time())});
    QVERIFY(m_rig->itemsAfter(15s) > 0);
    QVERIFY(waits());
}

// M20: a push that mended a trouble needs a poll to be seen, within the minute of grace.
void ForgePollerTest::pollsAtTheNextTickAfterAStop()
{
    Script s(u"s1"_s);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::passed(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    QCOMPARE(m_rig->itemsAfter(1min), 0); // nothing runs: every 5 minutes
    m_rig->board->apply({s.turnEnd(m_rig->board.time())});
    QCOMPARE(m_rig->itemsAfter(1s), 1);
    QCOMPARE(m_rig->itemsAfter(1min), 0); // once
    // At work again, and stopped again.
    m_rig->board->apply({s.turn(m_rig->board.time())});
    QCOMPARE(m_rig->itemsAfter(30s), 0);
    m_rig->board->apply({s.turnEnd(m_rig->board.time())});
    QCOMPARE(m_rig->itemsAfter(1s), 1);
    // A question stops it too.
    m_rig->board->apply({s.turn(m_rig->board.time())});
    QCOMPARE(m_rig->itemsAfter(30s), 0);
    m_rig->board->apply({s.ask(m_rig->board.time(), u"Which one?"_s)});
    QCOMPARE(m_rig->itemsAfter(1s), 1);
}

void ForgePollerTest::looksUpANewHeadCommitAtOnce()
{
    Script s(u"s1"_s);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::passed(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->pass(15s);
    m_rig->shop().pulls[12].headSha = kNextSha;
    m_rig->shop().commits[kNextSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kNextSha)});
    QCOMPARE(m_rig->itemsAfter(0s), 1);
    QCOMPARE(m_rig->forge(s).first().pulls.first().headSha, kNextSha);
    QVERIFY(hasFailingChecks(m_rig->forge(s)));
    // Also one that is not pushed yet, which must not be asked for again and again.
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kMainSha)});
    QCOMPARE(m_rig->itemsAfter(15s), 1);
    QCOMPARE(m_rig->itemsAfter(15s), 0);
    QVERIFY(m_rig->forge(s).first().pulls.first().isOpen());
}

void ForgePollerTest::looksUpABranchWithoutAPull()
{
    Script s(u"s1"_s);
    m_rig->shop().commits[kNextSha] = {FakeGitHub::passed(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"new"_s, kNextSha)});
    m_rig->poll();
    QCOMPARE(m_rig->forge(s).size(), 1);
    QVERIFY(m_rig->forge(s).first().pulls.isEmpty());
    QVERIFY(m_rig->forge(s).first().commit);
    QCOMPARE(m_rig->forge(s).first().commit->sha, kNextSha);
    QCOMPARE(m_rig->forge(s).first().commit->checks->state, u"passed"_s);
    QVERIFY(!m_rig->forge(s).first().commit->isOnDefaultBranch);

    m_rig->shop().pulls[12].headBranch = u"new"_s;
    m_rig->shop().pulls[12].headSha = kNextSha;
    QCOMPARE(m_rig->itemsAfter(2min), 0);
    QCOMPARE(m_rig->itemsAfter(3min), 1);
    QCOMPARE(m_rig->forge(s).first().pulls.size(), 1);
    QVERIFY(!m_rig->forge(s).first().commit); // the pull request has its checks
}

// They cost more of the quota, so only then.
void ForgePollerTest::asksForTheStepsWhileChecksGoOn()
{
    Script s(u"s1"_s);
    FakeGitHub::Check &test = m_rig->shop().commits[kFixSha].first();
    test.steps = {{u"Set up job"_s, u"COMPLETED"_s}, {u"Build"_s, u"IN_PROGRESS"_s}};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    const auto jobs = [&] { return m_rig->forge(s).first().pulls.first().checks->jobs; };
    QCOMPARE(jobs().size(), 1);
    QCOMPARE(jobs().first().steps, 0); // nobody knew yet that it runs
    m_rig->itemsAfter(1min);
    QCOMPARE(jobs().first().steps, 2);
    QCOMPARE(jobs().first().stepsDone, 1);
    QCOMPARE(jobs().first().step, u"Build"_s);
    m_rig->reopen(); // it is stored
    QCOMPARE(jobs().first().step, u"Build"_s);

    m_rig->shop().commits[kFixSha] = {FakeGitHub::passed(u"test"_s)};
    m_rig->itemsAfter(1min);
    QVERIFY(jobs().isEmpty());
    m_rig->pass(5min);
    m_rig->github.takeCalls();
    m_rig->poll();
    const QList<FakeGitHub::Call> calls = m_rig->github.takeCalls();
    QCOMPARE(calls.size(), 1);
    QVERIFY(!calls.first().query.contains("steps("_L1));
}

void ForgePollerTest::findsThePullAfterTheLastOne()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->link(s, {kFixUrl});
    m_rig->poll();
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    m_rig->itemsAfter(1min);
    QCOMPARE(m_rig->forge(s).first().pulls.first().state, u"merged"_s);
    QVERIFY(!m_rig->forge(s).first().commit);

    // More work on the same branch, with checks of its own.
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kNextSha)});
    m_rig->shop().commits[kNextSha] = {FakeGitHub::running(u"test"_s)};
    m_rig->itemsAfter(15s);
    QCOMPARE(m_rig->forge(s).first().pulls.size(), 1);
    QVERIFY(m_rig->forge(s).first().commit);
    // Then a pull request for it, without another commit.
    FakeGitHub::Pull second = m_rig->shop().pulls[12];
    second.state = u"OPEN"_s;
    second.headSha = kNextSha;
    second.updatedAt = kNoon + 1h;
    m_rig->shop().pulls.insert(13, second);
    m_rig->itemsAfter(5min);
    QCOMPARE(m_rig->forge(s).first().pulls.size(), 2);
    QCOMPARE(m_rig->forge(s).first().pulls.first().number, 13);
    QVERIFY(!m_rig->forge(s).first().commit);
}

void ForgePollerTest::readsTheDefaultBranchOnceADay()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"main"_s, kMainSha)});
    const auto asksForIt = [this] {
        m_rig->poll();
        const QList<FakeGitHub::Call> calls = m_rig->github.takeCalls();
        return !calls.isEmpty() && calls.first().query.contains("defaultBranchRef"_L1);
    };
    QVERIFY(asksForIt());
    QVERIFY(m_rig->forge(s).first().commit->isOnDefaultBranch);
    m_rig->pass(5min);
    QVERIFY(!asksForIt());
    m_rig->pass(24h);
    m_rig->work(s, {ForgeRig::repo(kShop, u"main"_s, kMainSha)});
    QVERIFY(asksForIt());
}

void ForgePollerTest::ignoresAForksPullOnTheDefaultBranch()
{
    Script s(u"s1"_s);
    // Even one that GitHub calls the repository's own.
    m_rig->shop().pulls[12].headBranch = u"main"_s;
    m_rig->work(s, {ForgeRig::repo(kShop, u"main"_s, kMainSha)});
    m_rig->poll();
    QVERIFY(m_rig->forge(s).first().pulls.isEmpty());
    QVERIFY(m_rig->forge(s).first().commit);
    m_rig->itemsAfter(5min);
    QVERIFY(m_rig->forge(s).first().pulls.isEmpty());
}

void ForgePollerTest::showsWhatIsNotPushed()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"new"_s, kNextSha)});
    m_rig->poll();
    QCOMPARE(m_rig->forge(s).first().status, u"not_pushed"_s);
    QCOMPARE(m_rig->forge(s).first().commit->status, u"not_pushed"_s);
    m_rig->shop().commits[kNextSha] = {};
    m_rig->itemsAfter(5min);
    QCOMPARE(m_rig->forge(s).first().status, QString());
    QVERIFY(!m_rig->forge(s).first().commit->checks); // it has none
}

// The pull request shows what the forge has, which is not what the session has.
void ForgePollerTest::tellsOfUnpushedCommitsOfAPull()
{
    Script s(u"s1"_s);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::passed(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    const auto pull = [&] { return m_rig->forge(s).first().pulls.first(); };
    QVERIFY(!pull().isUnpushed);

    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kNextSha)});
    m_rig->itemsAfter(15s);
    QVERIFY(pull().isUnpushed);
    QCOMPARE(pull().headSha, kFixSha);
    // It is the pull request that says it, not the branch.
    QCOMPARE(m_rig->forge(s).first().status, QString());
    QVERIFY(!m_rig->forge(s).first().commit);
    QCOMPARE(m_rig->itemsAfter(15s), 0);

    // At work it can push at any time, so the pull request is asked about every minute.
    m_rig->shop().pulls[12].headSha = kNextSha;
    m_rig->shop().commits[kNextSha] = {FakeGitHub::passed(u"test"_s)};
    QVERIFY(m_rig->itemsAfter(45s) > 0);
    QVERIFY(!pull().isUnpushed);
    QCOMPARE(pull().headSha, kNextSha);
    QCOMPARE(m_rig->itemsAfter(1min), 0);

    // Once it has stopped, every 5 minutes will do.
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, QString(40, u'd'))});
    m_rig->itemsAfter(15s);
    m_rig->board->apply({s.turnEnd(m_rig->board.time())});
    m_rig->itemsAfter(15s);
    QVERIFY(pull().isUnpushed);
    QCOMPARE(m_rig->itemsAfter(1min), 0);
}

// Another computer pushed to the branch: the commit of this one is only older.
void ForgePollerTest::isNotUnpushedWhenTheForgeIsAhead()
{
    Script s(u"s1"_s);
    m_rig->shop().commits[kFixSha] = {FakeGitHub::passed(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kMainSha)});
    m_rig->poll();
    m_rig->itemsAfter(15s);
    QVERIFY(!m_rig->forge(s).first().pulls.first().isUnpushed);
    // The forge has it, so there is no need to ask again.
    QCOMPARE(m_rig->itemsAfter(1min), 0);
}

void ForgePollerTest::showsLinkedPulls()
{
    Script s(u"s1"_s);
    FakeGitHub::Pull other;
    other.title = u"Older"_s;
    other.state = u"MERGED"_s;
    other.headBranch = u"old"_s;
    m_rig->shop().pulls.insert(3, other);
    FakeGitHub::Repository tool;
    tool.pulls.insert(5, other);
    m_rig->github.repositories.insert(u"example/tool"_s, tool);
    m_rig->work(s, {ForgeRig::repo(kShop, u"main"_s, kMainSha)});
    // In capitals, as somebody can write them.
    const QString url = u"https://github.com/Example/Shop/pull/3"_s;
    m_rig->link(s, {url, kFixUrl, u"https://github.com/example/tool/pull/5"_s,
                    u"https://bitbucket.example/a/b/pull/1"_s});
    m_rig->poll();
    const QList<RepoStatus> forge = m_rig->forge(s);
    QCOMPARE(forge.size(), 2);
    QCOMPARE(forge.at(0).pulls.size(), 2);
    QCOMPARE(forge.at(0).pulls.at(0).number, 12); // the open one first
    QCOMPARE(forge.at(0).pulls.at(1).url, url);
    QCOMPARE(forge.at(1).dir, QString());
    QCOMPARE(forge.at(1).repo, u"github.com/example/tool"_s);
    QCOMPARE(forge.at(1).pulls.first().number, 5);
}

void ForgePollerTest::followsAPushedTag()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"main"_s, kMainSha)});
    m_rig->poll();
    // A release of the default branch, whose runs have not begun.
    m_rig->shop().tags.insert(u"v1.7.0"_s, kNextSha);
    m_rig->shop().annotatedTags.insert(u"v1.7.0"_s);
    m_rig->push(s, {{kShop, u"v1.7.0"_s}});
    m_rig->itemsAfter(15s);
    QList<RepoStatus> forge = m_rig->forge(s);
    QCOMPARE(forge.size(), 1);
    QCOMPARE(forge.first().dir, u"."_s);
    QCOMPARE(forge.first().tags.size(), 1);
    TagStatus tag = forge.first().tags.first();
    QCOMPARE(tag.name, u"v1.7.0"_s);
    QCOMPARE(tag.url, u"https://github.com/example/shop/releases/tag/v1.7.0"_s);
    QCOMPARE(tag.sha, kNextSha);
    QVERIFY(!tag.checks);

    // Every minute while they may begin, then while they run.
    m_rig->shop().commits.insert(kNextSha, {FakeGitHub::running(u"release"_s, kNoon)});
    m_rig->itemsAfter(1min);
    QVERIFY(m_rig->forge(s).first().tags.first().checks);
    QCOMPARE(m_rig->forge(s).first().tags.first().checks->running, 1);
    m_rig->pass(20min);
    m_rig->itemsAfter(0s);
    m_rig->pass(1min);
    m_rig->poll();
    QVERIFY(m_rig->asked(kNextSha));
    m_rig->shop().commits[kNextSha] = {FakeGitHub::passed(u"release"_s)};
    m_rig->pass(1min);
    m_rig->poll();
    QVERIFY(m_rig->asked(kNextSha));
    QCOMPARE(m_rig->forge(s).first().tags.first().checks->state, u"passed"_s);
    // Then as any commit, and not at all after some hours.
    m_rig->pass(1min);
    m_rig->poll();
    QVERIFY(!m_rig->asked(kNextSha));
    m_rig->pass(5min);
    m_rig->poll();
    QVERIFY(m_rig->asked(kNextSha));
    m_rig->pass(6h);
    m_rig->poll();
    QVERIFY(!m_rig->asked(kNextSha));
    QCOMPARE(m_rig->forge(s).first().tags.first().checks->state, u"passed"_s);
}

void ForgePollerTest::looksForATagUntilItIsThere()
{
    Script s(u"s1"_s);
    m_rig->push(s, {{kShop, u"v2.0.0"_s}, {u"github.com/example/tool"_s, u"v0.1.0"_s}});
    m_rig->poll();
    QList<RepoStatus> forge = m_rig->forge(s);
    QCOMPARE(forge.size(), 2); // of repositories that the session does not work in
    QCOMPARE(forge.first().repo, kShop);
    QCOMPARE(forge.first().dir, QString());
    QCOMPARE(forge.first().tags.first().status, u"not_pushed"_s);
    QCOMPARE(forge.last().tags.first().status, u"no_access"_s);
    m_rig->github.takeCalls();
    m_rig->shop().tags.insert(u"v2.0.0"_s, kMainSha);
    m_rig->pass(1min);
    m_rig->poll();
    QVERIFY(m_rig->asked(u"v2.0.0"_s));
    forge = m_rig->forge(s);
    QCOMPARE(forge.first().tags.first().sha, kMainSha);
    QCOMPARE(forge.first().tags.first().checks->state, u"passed"_s);

    // Pushed again, as somebody does after moving it: looked up again.
    m_rig->shop().tags[u"v2.0.0"_s] = kFixSha;
    m_rig->pass(10s);
    m_rig->push(s, {{kShop, u"v2.0.0"_s}});
    QCOMPARE(m_rig->forge(s).first().tags.first().sha, QString()); // not looked up since
    m_rig->poll();
    QVERIFY(m_rig->asked(u"v2.0.0"_s));
    QCOMPARE(m_rig->forge(s).first().tags.first().sha, kFixSha);
}

void ForgePollerTest::keepsTheNewestTags()
{
    Script s(u"s1"_s);
    for (int i = 0; i < 7; ++i) {
        m_rig->push(s, {{kShop, u"v1.%1.0"_s.arg(i)}});
        m_rig->pass(1s);
    }
    m_rig->push(s, {{kShop, u"v1.2.0"_s}});
    const QList<TagLink> tags = m_rig->board->session(s.key()).tags;
    QCOMPARE(tags.size(), 5);
    QCOMPARE(tags.first().name, u"v1.2.0"_s);
    QCOMPARE(tags.first().linkedAt, m_rig->board.time());
    QCOMPARE(tags.at(1).name, u"v1.6.0"_s);
    QCOMPARE(tags.last().name, u"v1.3.0"_s);
}

void ForgePollerTest::leavesASettledPullAlone()
{
    Script s(u"s1"_s);
    m_rig->link(s, {kFixUrl});
    m_rig->work(s, {});
    m_rig->poll();
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    QCOMPARE(m_rig->itemsAfter(1min), 1);
    QCOMPARE(m_rig->forge(s).first().pulls.first().state, u"merged"_s);
    QVERIFY(!isSet(m_rig->forge(s).first().pulls.first().mergedAt));
    // It is asked about once more. What the forge says only then reaches the apps too.
    QSignalSpy changed(&*m_rig->board, &Board::sessionsChanged);
    m_rig->shop().pulls[12].mergedAt = kNoon + 20s;
    QCOMPARE(m_rig->itemsAfter(5min), 1);
    QCOMPARE(m_rig->forge(s).first().pulls.first().mergedAt, kNoon + 20s);
    QCOMPARE(changed.size(), 1);
    QCOMPARE(m_rig->itemsAfter(5min), 0);
    QCOMPARE(m_rig->itemsAfter(1h), 0);
    QCOMPARE(m_rig->forge(s).first().pulls.first().state, u"merged"_s);
}

// The forge's own time, not that of the poll which found it.
void ForgePollerTest::keepsWhenAPullWasMerged()
{
    Script s(u"s1"_s);
    m_rig->link(s, {kFixUrl});
    m_rig->work(s, {});
    m_rig->poll();
    QVERIFY(!isSet(m_rig->forge(s).first().pulls.first().mergedAt));
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    m_rig->shop().pulls[12].mergedAt = kNoon + 20s;
    QCOMPARE(m_rig->itemsAfter(1min), 1);
    QCOMPARE(m_rig->forge(s).first().pulls.first().mergedAt, kNoon + 20s);
    // That one is kept beside it, also when it is polled once more.
    QCOMPARE(m_rig->forge(s).first().pulls.first().mergeSeenAt, kNoon + 1min);
    QCOMPARE(m_rig->itemsAfter(5min), 1);
    m_rig->reopen();
    QCOMPARE(m_rig->forge(s).first().pulls.first().mergedAt, kNoon + 20s);
    QCOMPARE(m_rig->forge(s).first().pulls.first().mergeSeenAt, kNoon + 1min);
}

void ForgePollerTest::skipsArchivedAndEndedSessions()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->board->apply({s.end(m_rig->board.time())});
    QCOMPARE(m_rig->itemsAfter(59min), 1);
    QCOMPARE(m_rig->itemsAfter(2min), 0);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    QCOMPARE(m_rig->itemsAfter(5min), 1);
    m_rig->board->setArchived(s.key(), true);
    QCOMPARE(m_rig->itemsAfter(5min), 0);
    QCOMPARE(m_rig->forge(s).size(), 1); // and still shows
}

// Its pull request can be what I wait for.
void ForgePollerTest::goesOnForASessionThatIKeep()
{
    Script s(u"s1"_s);
    // A branch without a pull request beside it, which nobody asks about any more.
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha),
                    ForgeRig::repo(kShop, u"new"_s, kNextSha, u"other"_s)});
    m_rig->poll();
    m_rig->board->apply({s.end(m_rig->board.time())});
    m_rig->itemsAfter(59min);
    m_rig->board->setAttention(s.key(), u"on_hold"_s, {});
    QCOMPARE(m_rig->itemsAfter(2min), 0);
    // Every 15 minutes, also while its checks run.
    QCOMPARE(m_rig->itemsAfter(12min), 0);
    QCOMPARE(m_rig->itemsAfter(1min), 1);
    QCOMPARE(m_rig->itemsAfter(14min), 0);
    QCOMPARE(m_rig->itemsAfter(1min), 1);
    // Days later too, and the merge is told, as nobody was away for long.
    m_rig->notices.prMerged = true;
    m_rig->reopen();
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    QCOMPARE(m_rig->itemsAfter(15min), 1);
    QCOMPARE(m_rig->forge(s).first().pulls.first().state, u"merged"_s);
    const QList<Notice> notices = m_rig->board->noticesAfter(0);
    QCOMPARE(notices.size(), 1);
    QCOMPARE(notices.first().kind, u"pr_merged"_s);
    // None of them is open now.
    QCOMPARE(m_rig->itemsAfter(15min), 0);
    QCOMPARE(m_rig->itemsAfter(24h), 0);
}

void ForgePollerTest::stopsWhenIKeepItNoLonger()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->board->apply({s.end(m_rig->board.time())});
    m_rig->board->setAttention(s.key(), u"muted"_s, {});
    QCOMPARE(m_rig->itemsAfter(24h), 1);
    m_rig->board->setAttention(s.key(), u"normal"_s, {});
    QCOMPARE(m_rig->itemsAfter(1h), 0);
    // Archived by hand, it is not polled whatever its level.
    m_rig->board->setAttention(s.key(), u"muted"_s, {});
    m_rig->board->setArchived(s.key(), true);
    QCOMPARE(m_rig->itemsAfter(1h), 0);
}

void ForgePollerTest::asksOnceForTwoSessions()
{
    Script one(u"s1"_s);
    Script two(u"s2"_s);
    m_rig->work(one, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->work(two, {ForgeRig::repo(u"github.com/Example/Shop"_s, u"fix-login"_s, kFixSha)});
    QCOMPARE(m_rig->itemsAfter(0s), 1);
    QCOMPARE(m_rig->forge(one).first().pulls.size(), 1);
    QCOMPARE(m_rig->forge(two).first().pulls.size(), 1);
    QCOMPARE(m_rig->forge(two).first().repo, u"github.com/Example/Shop"_s);
}

void ForgePollerTest::asksForHundredsInTurns()
{
    constexpr int kCount = 300;
    for (int i = 0; i < kCount; ++i) {
        const QString path = u"example/r%1"_s.arg(i);
        FakeGitHub::Repository repository;
        repository.commits.insert(kMainSha, {FakeGitHub::passed(u"test"_s)});
        m_rig->github.repositories.insert(path, repository);
        Script s(u"s%1"_s.arg(i));
        m_rig->work(s, {ForgeRig::repo("github.com/"_L1 + path, u"main"_s, kMainSha)});
    }
    QSet<QString> asked;
    for (int tick = 0; tick < kCount / 20; ++tick) {
        m_rig->poll();
        const QList<FakeGitHub::Call> calls = m_rig->github.takeCalls();
        QCOMPARE(calls.size(), 1); // of one token
        QCOMPARE(calls.first().aliases, 20);
        for (int i = 0; i < 20; ++i)
            asked.insert(calls.first().variables.value(u"n%1"_s.arg(i)).toString());
        m_rig->pass(15s);
    }
    QCOMPARE(asked.size(), kCount); // everybody had a turn
    int shown = 0;
    const QList<Session> sessions = m_rig->board->sessions(false);
    for (const Session &session : sessions)
        shown += static_cast<int>(session.forge.size());
    QCOMPARE(shown, kCount);
}

void ForgePollerTest::aFailingQuestionKeepsNobodyWaiting()
{
    // 25 that the forge never answers, and one that came later.
    for (int i = 0; i < 25; ++i) {
        Script s(u"a%1"_s.arg(i, 2, 10, u'0'));
        m_rig->work(s, {ForgeRig::repo(u"github.com/aaa/r%1"_s.arg(i), u"main"_s, kMainSha)});
    }
    QJsonArray errors;
    for (int i = 0; i < 20; ++i) {
        errors.append(QJsonObject{{"message"_L1, "Something went wrong"_L1},
                                  {"path"_L1, QJsonArray{u"i%1"_s.arg(i)}}});
    }
    m_rig->github.moreErrors = errors;
    m_rig->poll();
    m_rig->pass(15s);
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->github.moreErrors = {};
    m_rig->pass(15s);
    m_rig->poll();
    m_rig->pass(15s);
    m_rig->poll();
    QCOMPARE(m_rig->forge(s).size(), 1);
}

void ForgePollerTest::knowsTheTimeLeft()
{
    Script s(u"s1"_s);
    FakeGitHub::Check passed = FakeGitHub::passed(u"test"_s);
    passed.startedAt = kNoon - 1h;
    passed.completedAt = kNoon - 1h + 10min;
    m_rig->shop().commits[kFixSha] = {passed};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->shop().commits[kFixSha] = {FakeGitHub::running(u"test"_s, kNoon + 2min)};
    m_rig->reopen(); // it is stored
    m_rig->itemsAfter(5min);
    QCOMPARE(m_rig->forge(s).first().pulls.first().checks->etaSeconds, 7 * 60);
}

// GitHub shows a job only once those before it are done, so the run of the commit before tells.
void ForgePollerTest::countsTheJobsOfAnEarlierRun()
{
    Script s(u"s1"_s);
    FakeGitHub::Check test = FakeGitHub::passed(u"test"_s);
    test.startedAt = kNoon - 1h;
    test.completedAt = kNoon - 50min;
    FakeGitHub::Check publish = FakeGitHub::passed(u"publish"_s);
    publish.startedAt = test.completedAt + 10s;
    publish.completedAt = publish.startedAt + 5min;
    m_rig->shop().commits[kFixSha] = {test, publish};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();

    const auto push = [&](Time begun) {
        m_rig->shop().pulls[12].headSha = kNextSha;
        m_rig->shop().commits[kNextSha] = {FakeGitHub::running(u"test"_s, begun)};
        m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kNextSha)});
        m_rig->itemsAfter(0s);
        return m_rig->forge(s).first().pulls.first().checks->etaSeconds;
    };
    m_rig->reopen(); // it is stored
    m_rig->pass(5min);
    QCOMPARE(push(kNoon + 2min), 7 * 60 + 10 + 5 * 60);

    // Somebody starts a job of the commit before again, so its run is not over any more.
    m_rig->shop().pulls[12].headSha = kFixSha;
    m_rig->shop().commits[kFixSha] = {test, FakeGitHub::running(u"publish"_s, kNoon + 5min)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->itemsAfter(1min);
    QCOMPARE(m_rig->forge(s).first().pulls.first().headSha, kFixSha);
    m_rig->reopen();
    m_rig->pass(1min);
    QCOMPARE(push(kNoon + 2min), 5 * 60); // "test" alone
}

void ForgePollerTest::stopsAskingWithARefusedToken()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    QVERIFY(m_rig->board->forgeTroubles().isEmpty());

    QSignalSpy troubles(&*m_rig->board, &Board::forgeTroublesChanged);
    QSignalSpy sessions(&*m_rig->board, &Board::sessionsChanged);
    m_rig->github.tokens["SECRET-1"].isRejected = true;
    QTest::ignoreMessage(QtWarningMsg,
                         QRegularExpression(u"^github.com \\(fallback\\): the token is refused"_s));
    QCOMPARE(m_rig->itemsAfter(1min), 0);
    QCOMPARE(troubles.size(), 1);
    QVERIFY(!sessions.isEmpty());
    QCOMPARE(m_rig->board->forgeTroubles().size(), 1);
    const ForgeTrouble trouble = m_rig->board->forgeTroubles().first();
    QCOMPARE(trouble.host, u"github.com"_s);
    QCOMPARE(trouble.kind, u"github"_s);
    QVERIFY(trouble.owners.isEmpty());
    QCOMPARE(trouble.trouble, u"rejected"_s);
    QCOMPARE(trouble.until, m_rig->board.time() + 1h);
    QCOMPARE(m_rig->forge(s).first().status, u"token_failing"_s);
    QCOMPARE(m_rig->forge(s).first().pulls.size(), 1); // what is known from before

    m_rig->pass(30min);
    m_rig->poll();
    QCOMPARE(m_rig->github.takeCalls().size(), 0);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->pass(30min);
    m_rig->poll(); // tries once, is refused again, and says nothing new in the log
    QCOMPARE(m_rig->github.takeCalls().size(), 1);
    QCOMPARE(m_rig->board->forgeTroubles().size(), 1);

    m_rig->github.tokens["SECRET-1"].isRejected = false;
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->itemsAfter(1h);
    QVERIFY(m_rig->board->forgeTroubles().isEmpty());
    QCOMPARE(m_rig->forge(s).first().status, QString());
}

void ForgePollerTest::neverTriesAnotherToken()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(u"gitlab.example/other/shop"_s, u"main"_s, kMainSha),
                    ForgeRig::repo(u"gitlab.example/team/shop"_s, u"main"_s, kMainSha, u"x"_s)});
    m_rig->poll();
    const QList<FakeGitLab::Request> requests = m_rig->gitlab.takeRequests();
    QVERIFY(!requests.isEmpty());
    for (const FakeGitLab::Request &request : requests)
        QVERIFY(request.path.startsWith("/projects/team%2Fshop"));
    QCOMPARE(m_rig->forge(s).size(), 1);
    QCOMPARE(m_rig->forge(s).first().status, u"no_access"_s);
}

void ForgePollerTest::waitsForTheQuota_data()
{
    QTest::addColumn<QByteArray>("retryAfter");
    QTest::addColumn<int>("resetMinutes"); // 0 for none
    QTest::addColumn<int>("minutes");
    QTest::newRow("what GitHub says in seconds") << "600"_ba << 30 << 10;
    QTest::newRow("until the quota is whole again") << ""_ba << 30 << 30;
    QTest::newRow("a little, when it does not say") << ""_ba << 0 << 1;
    QTest::newRow("a day at most") << "999999999"_ba << 0 << 24 * 60;
}

void ForgePollerTest::waitsForTheQuota()
{
    QFETCH(const QByteArray, retryAfter);
    QFETCH(const int, resetMinutes);
    QFETCH(const int, minutes);
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    FakeReply reply{403, R"({"message": "API rate limit exceeded"})", {}, {}};
    if (!retryAfter.isEmpty())
        reply.headers.emplaceBack("Retry-After", retryAfter);
    if (resetMinutes > 0) {
        const auto reset = std::chrono::duration_cast<std::chrono::seconds>(
            (kNoon + std::chrono::minutes(resetMinutes)).time_since_epoch());
        reply.headers.emplaceBack("X-RateLimit-Limit", "5000");
        reply.headers.emplaceBack("X-RateLimit-Remaining", "0");
        reply.headers.emplaceBack("X-RateLimit-Reset", QByteArray::number(qint64(reset.count())));
    }
    m_rig->github.always = reply;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"has no requests left until"_s));
    m_rig->poll();
    QCOMPARE(m_rig->github.takeCalls().size(), 1);
    QCOMPARE(m_rig->board->forgeTroubles().size(), 1);
    QCOMPARE(m_rig->board->forgeTroubles().first().trouble, u"rate_limited"_s);
    const Time until = kNoon + std::chrono::minutes(minutes);
    QCOMPARE(m_rig->board->forgeTroubles().first().until, until);

    m_rig->github.always.reset();
    m_rig->board.setTime(until - 1s);
    m_rig->poll();
    QCOMPARE(m_rig->github.takeCalls().size(), 0);
    QSignalSpy troubles(&*m_rig->board, &Board::forgeTroublesChanged);
    m_rig->board.setTime(until);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    QCOMPARE(m_rig->github.takeCalls().size(), 1);
    QCOMPARE(troubles.size(), 1);
    QVERIFY(m_rig->board->forgeTroubles().isEmpty());
}

void ForgePollerTest::asksLessWithLittleQuota()
{
    Script s(u"s1"_s);
    m_rig->github.tokens["SECRET-1"] = {false, 5000, 400, kNoon + 20min};
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    QCOMPARE(m_rig->itemsAfter(1min), 0); // a check runs, yet
    QCOMPARE(m_rig->itemsAfter(4min), 1);
    QVERIFY(m_rig->board->forgeTroubles().isEmpty());
    m_rig->github.tokens["SECRET-1"] = {false, 5000, 5000, kNoon + 80min};
    QCOMPARE(m_rig->itemsAfter(15min), 1);
    QCOMPARE(m_rig->itemsAfter(1min), 1);
    QCOMPARE(m_rig->itemsAfter(1min), 1);
}

void ForgePollerTest::showsNoAccess()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(u"github.com/example/secret"_s, u"fix"_s, kFixSha),
                    ForgeRig::repo(kShop, u"fix-login"_s, kFixSha, u"shop"_s)});
    m_rig->link(s, {u"https://github.com/example/shop/pull/99"_s});
    QCOMPARE(m_rig->itemsAfter(0s), 3);
    const QList<RepoStatus> forge = m_rig->forge(s);
    QCOMPARE(forge.size(), 2);
    QCOMPARE(forge.at(0).status, u"no_access"_s);
    QCOMPARE(forge.at(1).status, QString());
    QCOMPARE(forge.at(1).pulls.size(), 2);
    QCOMPARE(forge.at(1).pulls.at(1).number, 99);
    QCOMPARE(forge.at(1).pulls.at(1).status, u"no_access"_s);
    QCOMPARE(forge.at(1).pulls.at(1).url, u"https://github.com/example/shop/pull/99"_s);
    QCOMPARE(m_rig->itemsAfter(15s), 0); // it is no reason to ask more often
    // Somebody gives the token the repository.
    FakeGitHub::Repository secret;
    secret.commits.insert(kFixSha, {FakeGitHub::passed(u"test"_s)});
    m_rig->github.repositories.insert(u"example/secret"_s, secret);
    m_rig->itemsAfter(5min);
    QCOMPARE(m_rig->forge(s).at(0).status, QString());
    QCOMPARE(m_rig->forge(s).at(0).commit->checks->state, u"passed"_s);
}

void ForgePollerTest::asksAgainAfterANetworkError()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->github.always = FakeReply{502, "<html>", {}, {}};
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^github.com \\(fallback\\): .*502"_s));
    m_rig->poll();
    m_rig->pass(15s);
    m_rig->poll(); // and does not fill the log
    QCOMPARE(m_rig->github.takeCalls().size(), 2);
    QVERIFY(m_rig->board->forgeTroubles().isEmpty());
    m_rig->github.always.reset();
    QCOMPARE(m_rig->itemsAfter(15s), 1);
    QCOMPARE(m_rig->forge(s).size(), 1);
}

void ForgePollerTest::asksForgesBesideEachOther()
{
    Script s(u"s1"_s);
    FakeGitLab::Project project;
    project.id = 31;
    FakeGitLab::MergeRequest request;
    request.title = u"Add a cart"_s;
    request.sourceBranch = u"cart"_s;
    request.sha = kNextSha;
    project.mergeRequests.insert(4, request);
    m_rig->gitlab.projects.insert(u"team/platform/shop"_s, project);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha),
                    ForgeRig::repo(u"gitlab.example/team/platform/shop"_s, u"cart"_s, kNextSha,
                                   u"cart"_s)});
    // GitHub never answers, which is nothing to GitLab.
    m_rig->github.always = FakeReply{200, {}, {}, FakeReply::Way::Nothing};
    m_rig->poller->tick();
    QTRY_COMPARE(m_rig->forge(s).size(), 1);
    QCOMPARE(m_rig->forge(s).first().pulls.first().title, u"Add a cart"_s);
    QVERIFY(m_rig->poller->isAsking());
    // Nor is it asked twice at a time.
    m_rig->pass(15s);
    m_rig->poller->tick();
    QTRY_COMPARE(m_rig->github.callCount(), 1);
}

void ForgePollerTest::takesAFewItemsOfGitLab()
{
    for (int i = 0; i < 12; ++i) {
        FakeGitLab::Project project;
        project.id = 100 + i;
        project.commits.insert(kMainSha);
        m_rig->gitlab.projects.insert(u"team/p%1"_s.arg(i), project);
        Script s(u"s%1"_s.arg(i));
        m_rig->work(s, {ForgeRig::repo(u"gitlab.example/team/p%1"_s.arg(i), u"main"_s, kMainSha)});
    }
    const auto shown = [this] {
        int count = 0;
        const QList<Session> sessions = m_rig->board->sessions(false);
        for (const Session &session : sessions)
            count += static_cast<int>(session.forge.size());
        return count;
    };
    for (const int expected : {5, 10, 12}) {
        m_rig->poll();
        QCOMPARE(shown(), expected);
        m_rig->pass(15s);
    }
}

void ForgePollerTest::remembersAcrossARestart()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha),
                    ForgeRig::repo(kShop, u"main"_s, kMainSha, u"other"_s)});
    m_rig->poll();
    const QList<RepoStatus> before = m_rig->forge(s);
    QCOMPARE(before.size(), 2);
    m_rig->reopen();
    QCOMPARE(m_rig->forge(s), before);
    QCOMPARE(m_rig->itemsAfter(15s), 0);
}

void ForgePollerTest::forgetsWhatIsOld()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    m_rig->board->setArchived(s.key(), true);
    m_rig->pass(std::chrono::days(34));
    m_rig->poll();
    QCOMPARE(m_rig->forge(s).size(), 1);
    m_rig->pass(std::chrono::days(2));
    // All of it or nothing: the last step fails, and the first ones are undone.
    m_rig->board.run(u"INSERT INTO forge_notices (session_id, kind, subject, at) "
                     "VALUES ('x', 'x', 'x', '2000-01-01T00:00:00.000Z')"_s);
    m_rig->board.run(u"CREATE TRIGGER broken BEFORE DELETE ON forge_notices "
                     "BEGIN SELECT RAISE(ABORT, 'broken'); END"_s);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^cannot keep up with the forges"_s));
    m_rig->poll();
    m_rig->reopen();
    QCOMPARE(m_rig->forge(s).size(), 1);
    m_rig->board.run(u"DROP TRIGGER broken"_s);
    m_rig->poll();
    QVERIFY(m_rig->forge(s).isEmpty());
}

// However it is written.
void ForgePollerTest::warnsOfPlainHttp()
{
    QJsonObject entry = m_rig->gitLabEntry();
    entry.insert("api"_L1, entry["api"_L1].toString().replace("http:"_L1, "HTTP:"_L1));
    ForgePoller::Settings settings;
    settings.config = ForgeRig::configOf({entry});
    ForgePoller poller(*m_rig->board, m_rig->board.store(), settings);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"is plain HTTP"_s));
    poller.start();
    poller.stop();
}

void ForgePollerTest::tellsOnlyWhatChanged()
{
    Script one(u"s1"_s);
    Script two(u"s2"_s);
    m_rig->work(one, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->work(two, {ForgeRig::repo(u"github.com/example/tool"_s, u"main"_s, kMainSha)});
    m_rig->poll();
    QSignalSpy changed(&*m_rig->board, &Board::sessionsChanged);
    m_rig->itemsAfter(1min);
    QCOMPARE(changed.size(), 0); // the same as before
    m_rig->shop().commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    m_rig->itemsAfter(1min);
    QCOMPARE(changed.size(), 1);
    QCOMPARE(changed.first().first().value<QSet<QString>>(), QSet<QString>{one.key()});
}

void ForgePollerTest::neverHoldsUpTheBoard()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->github.always = FakeReply{200, {}, {}, FakeReply::Way::Drip};
    QElapsedTimer taken;
    taken.start();
    m_rig->poller->tick();
    QVERIFY(m_rig->poller->isAsking());
    QVERIFY2(taken.elapsed() < 2000, "the tick waited for the forge");
    // Others go on while the answer drips in.
    m_rig->board->apply({s.summary(m_rig->board.time(), u"Still here"_s)});
    QCOMPARE(m_rig->board->session(s.key()).summary, u"Still here"_s);
}

void ForgePollerTest::stopsInTheMiddle()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->github.always = FakeReply{200, {}, {}, FakeReply::Way::Nothing};
    m_rig->poller->tick();
    QTRY_COMPARE(m_rig->github.callCount(), 1);
    QElapsedTimer taken;
    taken.start();
    m_rig->poller->stop();
    QVERIFY(taken.elapsed() < 2000);
    QVERIFY(!m_rig->poller->isAsking());
    m_rig->poller.reset();
    QVERIFY(m_rig->forge(s).isEmpty()); // the board goes on without it
}

// The invented forge is on this computer, where only the collector's own user may send a token.
void ForgePollerTest::asksNothingOfItselfForOthers()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    const ForgeConfig config = ForgeRig::configOf({m_rig->gitHubEntry(u"SECRET-1"_s)});
    const QString digest = config.entries().first().digest();
    m_rig->poller->setByOthers({digest});
    m_rig->poller->setConfig(config);
    m_rig->poll();
    QCOMPARE(m_rig->github.callCount(), 0);
    QCOMPARE(m_rig->poller->tokens().first().state, u"failed"_s);

    // The same after a restart.
    m_rig->reopen();
    QCOMPARE(m_rig->poller->byOthers(), QSet<QString>{digest});
    m_rig->poll();
    QCOMPARE(m_rig->github.callCount(), 0);
    m_rig->poller->setByOthers({});
    m_rig->poller->setConfig(config);
    m_rig->poll();
    QVERIFY(m_rig->github.callCount() > 0);
}

void ForgePollerTest::takesANewTokenAtOnce()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    ForgePoller &poller = *m_rig->poller;
    QCOMPARE(poller.tokens().size(), 2);
    QCOMPARE(poller.tokens().first().state, u"new"_s);
    m_rig->github.tokens.clear();
    m_rig->poll();
    QCOMPARE(poller.tokens().first().state, u"rejected"_s);
    QVERIFY(isSet(poller.tokens().first().until));
    QCOMPARE(poller.troubles().size(), 1);

    m_rig->github.tokens.insert("SECRET-3", {});
    QSignalSpy troubles(&*m_rig->board, &Board::forgeTroublesChanged);
    poller.setConfig(ForgeRig::configOf({m_rig->gitLabEntry(), m_rig->gitHubEntry(u"SECRET-3"_s)}));
    QCOMPARE(troubles.size(), 1);
    QVERIFY(poller.troubles().isEmpty());
    QCOMPARE(poller.tokens().last().state, u"new"_s);
    QCOMPARE(m_rig->itemsAfter(0s), 1);
    QCOMPARE(poller.tokens().last().state, u"works"_s);
    QCOMPARE(poller.tokens().first().state, u"works"_s);
    QCOMPARE(m_rig->forge(s).first().pulls.first().number, 12);
}

// Someone can have given it more rights, or made it valid again.
void ForgePollerTest::asksAgainWithTheSameToken()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->github.tokens.clear();
    m_rig->poll();
    const ForgeConfig same =
        ForgeRig::configOf({m_rig->gitHubEntry(u"SECRET-1"_s), m_rig->gitLabEntry()});
    m_rig->poller->setConfig(same);
    QCOMPARE(m_rig->poller->tokens().first().state, u"rejected"_s); // nobody asked for it
    QCOMPARE(m_rig->itemsAfter(0s), 0);
    m_rig->github.tokens.insert("SECRET-1", {});
    m_rig->poller->setConfig(same, same.entries().first().id());
    QCOMPARE(m_rig->itemsAfter(0s), 1);
    QCOMPARE(m_rig->poller->tokens().first().state, u"works"_s);
}

void ForgePollerTest::looksAgainWhereItHadNoAccess()
{
    Script s(u"s1"_s);
    const FakeGitHub::Repository shop = m_rig->github.repositories.take(u"example/shop"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    QCOMPARE(m_rig->forge(s).first().status, u"no_access"_s);
    QCOMPARE(m_rig->itemsAfter(15s), 0);

    m_rig->github.repositories.insert(u"example/shop"_s, shop);
    m_rig->github.tokens.insert("SECRET-3", {});
    m_rig->poller->setConfig(ForgeRig::configOf({m_rig->gitHubEntry(u"SECRET-3"_s)}));
    QVERIFY(m_rig->itemsAfter(0s) > 0);
    QCOMPARE(m_rig->forge(s).first().status, QString());
    QCOMPARE(m_rig->forge(s).first().pulls.first().number, 12);
}

void ForgePollerTest::forgetsARemovedToken()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->poll();
    QCOMPARE(m_rig->forge(s).size(), 1);
    QSignalSpy changed(&*m_rig->board, &Board::sessionsChanged);
    m_rig->poller->setConfig({});
    QCOMPARE(changed.size(), 1);
    QVERIFY(m_rig->forge(s).isEmpty());
    QVERIFY(m_rig->poller->tokens().isEmpty());
    QCOMPARE(m_rig->itemsAfter(10min), 0);
}

void ForgePollerTest::dropsTheAnswerOfAReplacedToken()
{
    Script s(u"s1"_s);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->github.tokens.clear();
    m_rig->poller->tick();
    QVERIFY(m_rig->poller->isAsking());
    m_rig->poller->setConfig(
        ForgeRig::configOf({m_rig->gitHubEntry(u"SECRET-3"_s), m_rig->gitLabEntry()}));
    QTRY_VERIFY(!m_rig->poller->isAsking());
    QCOMPARE(m_rig->poller->tokens().first().state, u"new"_s);
    QVERIFY(m_rig->poller->troubles().isEmpty());
}

// A secondary that nobody follows (docs/one-app.md, "When it works, and when it is quiet").
void ForgePollerTest::asksNothingWhileQuiet()
{
    Script s(u"s1"_s);
    ForgePoller &poller = *m_rig->poller;
    poller.setQuiet(true);
    QVERIFY(poller.isQuiet());
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    QCOMPARE(m_rig->itemsAfter(0s), 0);
    QCOMPARE(m_rig->itemsAfter(10min), 0);
    QVERIFY(m_rig->github.takeCalls().isEmpty()); // not even to test the tokens
    QCOMPARE(poller.tokens().first().state, u"new"_s);
    QVERIFY(m_rig->forge(s).isEmpty());

    poller.setQuiet(false);
    QCOMPARE(m_rig->itemsAfter(0s), 1);
    QCOMPARE(m_rig->forge(s).first().pulls.first().number, 12);
    QCOMPARE(poller.tokens().first().state, u"works"_s);
    // What it knows still shows while it is quiet again.
    poller.setQuiet(true);
    QCOMPARE(m_rig->itemsAfter(5min), 0);
    QCOMPARE(m_rig->forge(s).first().pulls.first().number, 12);
}

void ForgePollerTest::asksAtOnceWhenFollowed()
{
    Script s(u"s1"_s);
    m_rig->tick = 10min; // so that only setQuiet() can make it ask
    m_rig->reopen();
    ForgePoller &poller = *m_rig->poller;
    poller.setQuiet(true);
    m_rig->work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    poller.start();
    QTest::qWait(2500); // past its first tick, to see that nothing happens
    QVERIFY(!poller.isAsking());
    QVERIFY(m_rig->github.takeCalls().isEmpty());

    poller.setQuiet(false);
    QTRY_VERIFY_WITH_TIMEOUT(!m_rig->forge(s).isEmpty() && !m_rig->forge(s).first().pulls.isEmpty(),
                             60'000);
}

void ForgePollerTest::testsTokensWithoutSessions()
{
    ForgePoller &poller = *m_rig->poller;
    // Good tokens for both GitHub and GitLab show "works" with no sessions at all, and are not
    // checked again once they have answered.
    m_rig->poll();
    QCOMPARE(poller.tokens().size(), 2);
    QCOMPARE(poller.tokens().at(0).state, u"works"_s);
    QCOMPARE(poller.tokens().at(1).state, u"works"_s);
    QVERIFY(m_rig->board->forgeTroubles().isEmpty());
    QCOMPARE(m_rig->github.takeCalls().size(), 1);
    QCOMPARE(m_rig->gitlab.takeRequests().size(), 1);
    m_rig->pass(15s);
    m_rig->poll();
    QCOMPARE(m_rig->github.takeCalls().size(), 0);
    QCOMPARE(m_rig->gitlab.takeRequests().size(), 0);

    // Wrong tokens show "rejected" and raise the banner, without leaking the token.
    QSignalSpy troubles(&*m_rig->board, &Board::forgeTroublesChanged);
    QJsonObject badGitLab = m_rig->gitLabEntry();
    badGitLab.insert("token"_L1, u"BAD-GL-SECRET"_s);
    const ForgeConfig bad = ForgeRig::configOf({m_rig->gitHubEntry(u"BAD-GH-SECRET"_s), badGitLab});
    poller.setConfig(bad);
    QTest::ignoreMessage(QtWarningMsg,
                         QRegularExpression(u"^github.com \\(fallback\\): the token is refused"_s));
    QTest::ignoreMessage(QtWarningMsg,
                         QRegularExpression(u"^gitlab.example \\(team\\): the token is refused"_s));
    m_rig->poll();
    QCOMPARE(poller.tokens().at(0).state, u"rejected"_s);
    QCOMPARE(poller.tokens().at(1).state, u"rejected"_s);
    QVERIFY(!troubles.isEmpty());
    QCOMPARE(m_rig->board->forgeTroubles().size(), 2);
    QCOMPARE(m_rig->board->forgeTroubles().at(0).trouble, u"rejected"_s);
    QCOMPARE(m_rig->board->forgeTroubles().at(1).trouble, u"rejected"_s);

    // Saving a token again tests it again without a session.
    m_rig->github.tokens.insert("BAD-GH-SECRET", {});
    m_rig->gitlab.tokens.insert("BAD-GL-SECRET", {});
    poller.setConfig(bad, bad.entries().at(0).id());
    m_rig->poll();
    QCOMPARE(poller.tokens().at(0).state, u"works"_s);
    QCOMPARE(poller.tokens().at(1).state, u"rejected"_s);
    QCOMPARE(m_rig->board->forgeTroubles().size(), 1);
    poller.setConfig(bad, bad.entries().at(1).id());
    m_rig->poll();
    QCOMPARE(poller.tokens().at(1).state, u"works"_s);
    QVERIFY(m_rig->board->forgeTroubles().isEmpty());

    // An unreachable host shows "failed" ("no answer"), and is tried again without a session.
    m_rig->github.always = FakeReply{502, "<html>", {}, {}};
    m_rig->gitlab.instead = [](const FakeGitLab::Request &) {
        return FakeReply{502, "<html>", {}, {}};
    };
    const ForgeConfig fresh =
        ForgeRig::configOf({m_rig->gitHubEntry(u"SECRET-1"_s), m_rig->gitLabEntry()});
    poller.setConfig(fresh);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^github.com \\(fallback\\): .*502"_s));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^gitlab.example \\(team\\): .*502"_s));
    m_rig->poll();
    QCOMPARE(poller.tokens().at(0).state, u"failed"_s);
    QCOMPARE(poller.tokens().at(1).state, u"failed"_s);
    QVERIFY(m_rig->board->forgeTroubles().isEmpty());
    m_rig->github.takeCalls();
    m_rig->gitlab.takeRequests();

    m_rig->github.always.reset();
    m_rig->gitlab.instead = {};
    m_rig->pass(15s);
    m_rig->poll();
    QCOMPARE(m_rig->github.takeCalls().size(), 1);
    QCOMPARE(m_rig->gitlab.takeRequests().size(), 1);
    QCOMPARE(poller.tokens().at(0).state, u"works"_s);
    QCOMPARE(poller.tokens().at(1).state, u"works"_s);
}

QTEST_GUILESS_MAIN(ForgePollerTest)
#include "tst_forgepoller.moc"
