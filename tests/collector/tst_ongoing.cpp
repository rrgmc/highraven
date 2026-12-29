#include "ForgeRig.h"

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

// The switch for work without an end, which keeps the session on the board (docs/collector.md,
// "Ongoing").
class OngoingTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void changesNoStatus();
    void isKeptThroughAQuietWeek();
    void changesNoNotice();
    void turningItRepeatsNoNotice();

private:
    // It made the pull request for "fix-login", whose check runs, and stopped.
    void makeAPull(Script &script);
    void prompt(Script &script); // mine, and the turn after it
    void end(Script &script);
    void turnOn(const Script &script, bool isOn = true);
    void merge();
    // A minute at a time, as the collector ticks.
    void pass(std::chrono::minutes time);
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

void OngoingTest::merge()
{
    FakeGitHub::Pull &pull = m_rig->shop().pulls[12];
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

void OngoingTest::changesNoStatus()
{
    Script s(u"s1"_s), other(u"s2"_s);
    makeAPull(s);
    makeAPull(other);
    turnOn(s);
    merge();
    pass(1min);
    prompt(s);
    prompt(other);
    pass(1min);
    const Session ongoing = m_rig->board->session(s.key());
    QCOMPARE(ongoing.switches, QStringList{u"ongoing"_s});
    QCOMPARE(ongoing.status.kind, SessionStatus::Kind::Finished);
    QCOMPARE(ongoing.status, m_rig->board->session(other.key()).status);
    QCOMPARE(ongoing.work, m_rig->board->session(other.key()).work);
}

void OngoingTest::isKeptThroughAQuietWeek()
{
    Script ongoing(u"s1"_s), favorite(u"s2"_s), other(u"s3"_s);
    makeAPull(ongoing);
    makeAPull(favorite);
    makeAPull(other);
    turnOn(ongoing);
    m_rig->board->setSwitches(favorite.key(), {{u"favorite"_s, true}});
    merge();
    pass(1min);
    for (int day = 0; day < 8; ++day) {
        m_rig->itemsAfter(24h);
        m_rig->board->tick();
    }
    for (const Script &s : {ongoing, favorite}) {
        const Session session = m_rig->board->session(s.key());
        QVERIFY(!session.archived && !session.stale);
    }
    QVERIFY(m_rig->board->session(other.key()).archived);
    QCOMPARE(m_rig->board->sessions(false).size(), 2);
}

void OngoingTest::changesNoNotice()
{
    m_rig->notices.prMerged = true;
    m_rig->startOver();
    Script s(u"s1"_s), other(u"s2"_s);
    makeAPull(s);
    makeAPull(other);
    turnOn(s);
    pass(1min);
    merge();
    pass(3min);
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

QTEST_GUILESS_MAIN(OngoingTest)
#include "tst_ongoing.moc"
