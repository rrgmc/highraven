#include "ForgeRig.h"

#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

using Kind = SessionStatus::Kind;

namespace
{

const QString kMoreUrl = u"https://github.com/example/shop/pull/13"_s;

} // namespace

// The switch for work without an end: "Merged" is news, until my next prompt (docs/collector.md,
// "Ongoing").
class OngoingTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void isOffered();
    void whichMergeIsNews_data();
    void whichMergeIsNews();
    void readsMergedUntilMyNextPrompt();
    void onlyMyPromptEndsIt();
    void aMergeThatIsFoundAfterMyPrompt();
    void aMergeFromLongBeforeMyPrompt();
    void aMergeWithoutATime();
    void anotherMergeIsNewsAgain();
    void whatElseThereIsComesFirst();
    void anEndedSessionReadsEnded();
    void turnedOnAndOff();
    void staysAfterARestart();
    void isKeptThroughAQuietWeek();
    void changesNoNotice();
    void turningItRepeatsNoNotice();
    void isFilteredByWhatItReads();

private:
    // It made the pull request for "fix-login", whose check runs, and stopped.
    void makeAPull(Script &script);
    void prompt(Script &script); // mine, and the turn after it
    void end(Script &script);
    void turnOn(const Script &script, bool isOn = true);
    void merge(int number = 12);
    // A minute at a time, as the collector ticks.
    void pass(std::chrono::minutes time);
    SessionStatus status(const Script &script);
    QStringList kindsOf(const Script &script);

    std::unique_ptr<ForgeRig> m_rig;
};

void OngoingTest::init()
{
    m_rig = std::make_unique<ForgeRig>();
}

void OngoingTest::makeAPull(Script &script)
{
    m_rig->work(script, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    m_rig->link(script, {kFixUrl});
    m_rig->poll();
    end(script);
    m_rig->board->tick();
}

void OngoingTest::prompt(Script &script)
{
    m_rig->pass(1s);
    m_rig->board->apply({script.turn(m_rig->board.time())});
    end(script);
}

void OngoingTest::end(Script &script)
{
    m_rig->pass(1s);
    m_rig->board->apply({script.turnEnd(m_rig->board.time())});
    m_rig->pass(1s);
}

void OngoingTest::turnOn(const Script &script, bool isOn)
{
    m_rig->board->setSwitches(script.key(), {{u"ongoing"_s, isOn}});
}

void OngoingTest::merge(int number)
{
    FakeGitHub::Pull &pull = m_rig->shop().pulls[number];
    pull.state = u"MERGED"_s;
    pull.mergedAt = m_rig->board.time();
}

void OngoingTest::pass(std::chrono::minutes time)
{
    for (auto passed = 0min; passed < time; passed += 1min) {
        m_rig->itemsAfter(1min);
        m_rig->board->tick();
    }
}

SessionStatus OngoingTest::status(const Script &script)
{
    return m_rig->board->session(script.key()).status;
}

QStringList OngoingTest::kindsOf(const Script &script)
{
    QStringList kinds;
    const QList<Notice> notices = m_rig->board->noticesAfter(0);
    for (const Notice &notice : notices) {
        if (notice.sessionId == script.key())
            kinds.append(notice.kind);
    }
    return kinds;
}

void OngoingTest::isOffered()
{
    const AttentionTable table = AttentionTable::builtIn();
    const AttentionSwitch *ongoing = table.switchOf(u"ongoing"_s);
    QVERIFY(ongoing);
    QCOMPARE(ongoing->choice.name, u"Ongoing"_s);
    QVERIFY(ongoing->choice.about.endsWith(u'.'));
    QVERIFY(ongoing->choice.icon.startsWith("lucide:"_L1));
    QVERIFY(ongoing->isKept && ongoing->isMergeNews);
}

void OngoingTest::whichMergeIsNews_data()
{
    QTest::addColumn<Time>("mergedAt");
    QTest::addColumn<Time>("seenAt");
    QTest::addColumn<Time>("prompt");
    QTest::addColumn<bool>("isNews");
    const Time merged = kNoon;
    const Time seen = kNoon + 4min;
    QTest::newRow("no prompt yet") << merged << seen << kNoTime << true;
    QTest::newRow("before the merge") << merged << seen << merged - 1min << true;
    QTest::newRow("before it was found") << merged << seen << merged + 1min << true;
    QTest::newRow("as it was found") << merged << seen << seen << true;
    QTest::newRow("after it was found") << merged << seen << seen + 1ms << false;
    QTest::newRow("found late") << merged << merged + 1h << merged + 20min << true;
    QTest::newRow("found much later") << merged << merged + 24h << merged + 21min << false;
    // As one that an older version stored.
    QTest::newRow("found at an unknown time") << merged << kNoTime << merged + 20min << true;
    QTest::newRow("and long ago") << merged << kNoTime << merged + 21min << false;
    // The forge's clock is ahead.
    QTest::newRow("merged after it was found") << seen + 2min << seen << seen + 1min << false;
    QTest::newRow("merged at an unknown time") << kNoTime << seen << merged << false;
    QTest::newRow("the same with no prompt") << kNoTime << seen << kNoTime << false;
}

void OngoingTest::whichMergeIsNews()
{
    QFETCH(const Time, mergedAt);
    QFETCH(const Time, seenAt);
    QFETCH(const Time, prompt);
    QFETCH(const bool, isNews);
    Session session;
    session.state = SessionState::Finished;
    session.myPromptAt = prompt;
    PullStatus pull;
    pull.url = kFixUrl;
    pull.state = u"merged"_s;
    pull.mergedAt = mergedAt;
    pull.mergeSeenAt = seenAt;
    RepoStatus repo;
    repo.pulls = {pull};
    session.forge = {repo};
    QCOMPARE(statusOf(session).kind, Kind::Merged);
    QCOMPARE(statusWithNewMerges(session).kind, isNews ? Kind::Merged : Kind::Idle);
}

// Beside a session of the same pull request without the switch, which stays as it is.
void OngoingTest::readsMergedUntilMyNextPrompt()
{
    Script s(u"s1"_s), other(u"s2"_s);
    makeAPull(s);
    makeAPull(other);
    turnOn(s);
    pass(1min);
    QVERIFY(status(s).kind != Kind::Merged);
    merge();
    pass(1min);
    QCOMPARE(status(s).kind, Kind::Merged);
    QCOMPARE(status(s).pull, kFixUrl);
    prompt(s);
    prompt(other);
    QCOMPARE(status(s).kind, Kind::Idle);
    QCOMPARE(status(s).pull, QString());
    QCOMPARE(status(other).kind, Kind::Merged);
    // Also in the list, and when the merged one is polled once more.
    pass(10min);
    QCOMPARE(m_rig->board->session(s.key()).switches, QStringList{u"ongoing"_s});
    const QList<Session> sessions = m_rig->board->sessions(false);
    for (const Session &session : sessions)
        QCOMPARE(session.status.kind, session.id == s.key() ? Kind::Idle : Kind::Merged);
}

void OngoingTest::onlyMyPromptEndsIt()
{
    Script s(u"s1"_s);
    makeAPull(s);
    turnOn(s);
    merge();
    pass(1min);
    Event own = s.turn(m_rig->board.time());
    own.isOwnPrompt = true;
    m_rig->board->apply({own});
    QCOMPARE(status(s).kind, Kind::Working);
    end(s);
    QCOMPARE(status(s).kind, Kind::Merged);
    Event report = s.turn(m_rig->board.time());
    report.forReport = true;
    m_rig->board->apply({report});
    end(s);
    QCOMPARE(status(s).kind, Kind::Merged);
    prompt(s);
    QCOMPARE(status(s).kind, Kind::Idle);
}

// Nobody could see "Merged" yet when I wrote it.
void OngoingTest::aMergeThatIsFoundAfterMyPrompt()
{
    Script s(u"s1"_s);
    makeAPull(s);
    turnOn(s);
    pass(1min);
    merge();
    prompt(s);
    QVERIFY(status(s).kind != Kind::Merged);
    pass(5min);
    QCOMPARE(status(s).kind, Kind::Merged);
    prompt(s);
    QCOMPARE(status(s).kind, Kind::Idle);
}

// As one that the agent only named.
void OngoingTest::aMergeFromLongBeforeMyPrompt()
{
    merge();
    m_rig->pass(24h);
    Script s(u"s1"_s);
    m_rig->work(s, {});
    turnOn(s);
    m_rig->link(s, {kFixUrl});
    m_rig->poll();
    end(s);
    QCOMPARE(m_rig->forge(s).first().pulls.first().state, u"merged"_s);
    QCOMPARE(status(s).kind, Kind::Idle);
    turnOn(s, false);
    QCOMPARE(status(s).kind, Kind::Merged);
}

void OngoingTest::aMergeWithoutATime()
{
    Script s(u"s1"_s), other(u"s2"_s);
    makeAPull(s);
    makeAPull(other);
    turnOn(s);
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    pass(1min);
    QCOMPARE(status(s).kind, Kind::Idle);
    QCOMPARE(status(other).kind, Kind::Merged);
}

void OngoingTest::anotherMergeIsNewsAgain()
{
    Script s(u"s1"_s);
    makeAPull(s);
    turnOn(s);
    merge();
    pass(1min);
    FakeGitHub::Pull second = m_rig->shop().pulls[12];
    second.state = u"OPEN"_s;
    second.mergedAt = kNoTime;
    second.headBranch = u"more"_s;
    second.headSha = kNextSha;
    m_rig->shop().pulls.insert(13, second);
    m_rig->shop().commits[kNextSha] = {FakeGitHub::running(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"more"_s, kNextSha)});
    m_rig->link(s, {kMoreUrl});
    end(s);
    pass(1min);
    QCOMPARE(status(s).kind, Kind::Waiting);
    QCOMPARE(status(s).pull, kMoreUrl);
    merge(13);
    pass(1min);
    // By the one that is news, and not by the first one.
    QCOMPARE(status(s).kind, Kind::Merged);
    QCOMPARE(status(s).pull, kMoreUrl);
    prompt(s);
    QCOMPARE(status(s).kind, Kind::Idle);
    turnOn(s, false);
    QCOMPARE(status(s).kind, Kind::Merged);
}

void OngoingTest::whatElseThereIsComesFirst()
{
    Script s(u"s1"_s);
    makeAPull(s);
    turnOn(s);
    merge();
    pass(1min);
    prompt(s);
    m_rig->board->apply({s.question(m_rig->board.time(), u"Which one?"_s)});
    QCOMPARE(status(s).kind, Kind::NeedsYou);
    QVERIFY(dependsOnMe(m_rig->board->session(s.key())));
    m_rig->pass(1s);
    // A branch with work that no pull request has.
    m_rig->shop().commits[kNextSha] = {FakeGitHub::passed(u"test"_s)};
    m_rig->work(s, {ForgeRig::repo(kShop, u"new"_s, kMainSha)});
    m_rig->work(s, {ForgeRig::repo(kShop, u"new"_s, kNextSha)});
    end(s);
    pass(31min);
    QCOMPARE(status(s).kind, Kind::NotLanded);
}

void OngoingTest::anEndedSessionReadsEnded()
{
    Script s(u"s1"_s);
    makeAPull(s);
    turnOn(s);
    merge();
    pass(1min);
    m_rig->board->apply({s.end(m_rig->board.time())});
    QCOMPARE(status(s).kind, Kind::Merged);
    prompt(s);
    m_rig->board->apply({s.end(m_rig->board.time())});
    QCOMPARE(status(s).kind, Kind::Ended);
}

// For one that reads "Merged" already.
void OngoingTest::turnedOnAndOff()
{
    Script s(u"s1"_s);
    makeAPull(s);
    merge();
    pass(1min);
    QCOMPARE(status(s).kind, Kind::Merged);
    // I have not prompted it since, so it is news still.
    turnOn(s);
    QCOMPARE(status(s).kind, Kind::Merged);
    turnOn(s, false);
    prompt(s);
    QCOMPARE(status(s).kind, Kind::Merged);
    // I have, so it reads "Idle" at once, and the apps are told.
    const QSignalSpy changed(&*m_rig->board, &Board::sessionsChanged);
    turnOn(s);
    QCOMPARE(status(s).kind, Kind::Idle);
    turnOn(s, false);
    QCOMPARE(status(s).kind, Kind::Merged);
    QCOMPARE(changed.count(), 2);
}

void OngoingTest::staysAfterARestart()
{
    Script news(u"s1"_s), old(u"s2"_s);
    makeAPull(news);
    makeAPull(old);
    turnOn(news);
    turnOn(old);
    merge();
    pass(1min);
    prompt(old);
    // The poll that found it is stored too, or my prompt would seem to come before anybody knew.
    m_rig->reopen();
    QCOMPARE(status(news).kind, Kind::Merged);
    QCOMPARE(status(old).kind, Kind::Idle);
    pass(6min);
    QCOMPARE(status(news).kind, Kind::Merged);
    QCOMPARE(status(old).kind, Kind::Idle);
}

void OngoingTest::isKeptThroughAQuietWeek()
{
    Script old(u"s1"_s), news(u"s2"_s), other(u"s3"_s);
    makeAPull(old);
    makeAPull(news);
    makeAPull(other);
    turnOn(old);
    turnOn(news);
    merge();
    pass(1min);
    prompt(old);
    for (int day = 0; day < 8; ++day) {
        m_rig->itemsAfter(24h);
        m_rig->board->tick();
    }
    for (const Script &s : {old, news}) {
        const Session session = m_rig->board->session(s.key());
        QVERIFY(!session.archived && !session.stale);
    }
    QCOMPARE(status(old).kind, Kind::Idle);
    QCOMPARE(status(news).kind, Kind::Merged); // I have not been back
    QVERIFY(m_rig->board->session(other.key()).archived);
    QCOMPARE(m_rig->board->sessions(false).size(), 2);
}

// The same as for a session without it, also when "Merged" does not show any more.
void OngoingTest::changesNoNotice()
{
    m_rig->notices.prMerged = true;
    m_rig->startOver();
    Script s(u"s1"_s), other(u"s2"_s);
    makeAPull(s);
    makeAPull(other);
    turnOn(s);
    pass(1min);
    // It has no time, so it never shows. Both are told of it.
    m_rig->shop().pulls[12].state = u"MERGED"_s;
    pass(3min);
    QCOMPARE(status(s).kind, Kind::Idle);
    const QStringList both{u"pr_merged"_s, u"all_merged"_s};
    QCOMPARE(kindsOf(s), both);
    QCOMPARE(kindsOf(other), both);
    prompt(s);
    prompt(other);
    pass(3min);
    QCOMPARE(kindsOf(s), both);
    QCOMPARE(kindsOf(other), both);
}

void OngoingTest::turningItRepeatsNoNotice()
{
    Script s(u"s1"_s);
    makeAPull(s);
    merge();
    pass(3min);
    QCOMPARE(kindsOf(s), QStringList{u"all_merged"_s});
    prompt(s);
    for (const bool isOn : {true, false}) {
        turnOn(s, isOn);
        pass(3min);
        QCOMPARE(kindsOf(s), QStringList{u"all_merged"_s});
    }
}

void OngoingTest::isFilteredByWhatItReads()
{
    Script s(u"s1"_s);
    makeAPull(s);
    turnOn(s);
    merge();
    pass(1min);
    const auto isIn = [this](const QString &status) {
        SessionFilter filter;
        filter.status.include = {status};
        return !m_rig->board->activity({}, 10, filter).entries.isEmpty();
    };
    QVERIFY(isIn(u"merged"_s) && !isIn(u"idle"_s));
    prompt(s);
    QVERIFY(!isIn(u"merged"_s) && isIn(u"idle"_s));
}

QTEST_GUILESS_MAIN(OngoingTest)
#include "tst_ongoing.moc"
