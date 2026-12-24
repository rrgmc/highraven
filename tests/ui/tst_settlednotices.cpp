// The whole way: the collector tells of a question, this computer shows it, and takes it away once
// the session of the UI's copy says that it was answered.
#include "../collector/TestServer.h"
#include "../notices/FakeNotifier.h"
#include "notices/Notices.h"
#include "paired/CollectorWatch.h"
#include "secure/TestTls.h"
#include "support/Wait.h"
#include "ui/SettledNotices.h"
#include "ui/data/CollectorData.h"
#include "ui/data/PairedChoice.h"

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

class SettledNoticesTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void anAnswer();
    void anAnswerWhileThisProgramWasClosed();
    void aSessionPutAway();
    void aSessionThatIsOpened();

private:
    void start();
    void stop();
    void ask(Script &session, Time time);

    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<TestServer> m_collector;
    Shown m_shown;
    std::unique_ptr<PairedChoice> m_choice;
    std::unique_ptr<Notices> m_notices;
    std::unique_ptr<CollectorData> m_data;
    std::unique_ptr<SettledNotices> m_settled;
};

void SettledNoticesTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
    NoticeRules rules;
    rules.computers = NoticeRules::Computers::All;
    m_collector =
        std::make_unique<TestServer>(LiveStream::Timing{}, QTimeZone::UTC, QtHttpServer::Limits{},
                                     quint16(0), TestServer::identity(), rules);
    KnownCollector known;
    known.id = TestServer::identity().fingerprint();
    known.name = u"Home"_s; // as it calls itself
    known.watcherToken = kWatcherToken.toUtf8();
    known.uiToken = kToken.toUtf8();
    known.last = HostPort{u"127.0.0.1"_s, m_collector->server.port()};
    QString error;
    const bool done =
        PairedList(AppPaths(m_folder->path()))
            .change([&known](PairedList::Content &list) { list.collectors = {known}; }, &error);
    QVERIFY2(done, qPrintable(error));
    m_shown.list.clear();
    m_shown.names.clear();
    m_shown.withdrawn.clear();
    start();
}

void SettledNoticesTest::cleanup()
{
    stop();
    m_collector.reset();
}

void SettledNoticesTest::start()
{
    const AppPaths paths(m_folder->path());
    m_choice = std::make_unique<PairedChoice>(
        paths, CollectorLink::Timing{
                   .lookEvery = 1s, .firstPause = 20ms, .lastPause = 50ms, .searchFor = 50ms});
    Notices::Options options;
    options.now = [] { return kNoon; };
    m_notices = std::make_unique<Notices>(
        paths, *m_choice->watch(), std::make_unique<FakeNotifier>(m_shown), QString(), options);
    m_data = std::make_unique<CollectorData>(*m_choice);
    m_settled = std::make_unique<SettledNotices>(*m_data, *m_notices, 10ms);
    m_data->start();
    m_notices->start();
    QTRY_VERIFY(m_data->isLive());
    QTRY_COMPARE(m_notices->from(), u"Home"_s);
}

void SettledNoticesTest::stop()
{
    m_settled.reset();
    m_data.reset();
    m_notices.reset();
    m_choice.reset();
}

void SettledNoticesTest::ask(Script &session, Time time)
{
    Board &board = *m_collector->board;
    board.apply({session.turn(time), session.question(time, u"Which one?"_s)});
    m_collector->board.setTime(time + 1min);
    board.tick();
}

void SettledNoticesTest::anAnswer()
{
    Script first(u"s1"_s);
    Script second(u"s2"_s);
    ask(first, kNoon);
    ask(second, kNoon + 2min);
    QTRY_COMPARE(m_shown.stillThere().size(), 2);
    QTRY_VERIFY(m_data->find(second.key()));
    m_collector->board->apply({first.turn(kNoon + 4min)});
    QTRY_COMPARE(m_shown.stillThere().size(), 1);
    // The other one still waits.
    QTRY_COMPARE(m_data->find(first.key())->session.state, SessionState::Working);
    QVERIFY(staysFalse([this] { return m_shown.stillThere().isEmpty(); }, 200ms));
    QCOMPARE(m_shown.notices().last().sessionId, second.key());
    m_collector->board->apply({second.turn(kNoon + 5min)});
    QTRY_COMPARE(m_shown.stillThere().size(), 0);
}

void SettledNoticesTest::anAnswerWhileThisProgramWasClosed()
{
    Script session(u"s1"_s);
    ask(session, kNoon);
    QTRY_COMPARE(m_shown.stillThere().size(), 1);
    stop();
    m_collector->board->apply({session.turn(kNoon + 2min)});
    start();
    QTRY_COMPARE(m_shown.stillThere().size(), 0);
}

void SettledNoticesTest::aSessionPutAway()
{
    Script session(u"s1"_s);
    ask(session, kNoon);
    QTRY_COMPARE(m_shown.stillThere().size(), 1);
    QTRY_VERIFY(m_data->find(session.key()));
    const auto archived = m_data->needArchived(); // then the copy still has it
    m_data->setArchived(session.key(), true);
    QTRY_COMPARE(m_shown.stillThere().size(), 0);
}

// Its notification goes, here and in what the other devices are told, though it still waits.
void SettledNoticesTest::aSessionThatIsOpened()
{
    Script first(u"s1"_s);
    Script second(u"s2"_s);
    ask(first, kNoon);
    ask(second, kNoon + 2min);
    QTRY_COMPARE(m_shown.stillThere().size(), 2);
    QTRY_VERIFY(m_data->find(second.key()));
    emit m_data->sessionOpened(first.key());
    QCOMPARE(m_notices->mayShowAny(), true);
    QTRY_COMPARE(m_collector->board->handledNotices().size(), 1);
    QTRY_COMPARE(m_shown.stillThere().size(), 1);
    QCOMPARE(m_data->find(first.key())->session.state, SessionState::NeedsInput);
    // The page and the terminal count as well.
    emit m_data->terminalWanted(second.key());
    QTRY_COMPARE(m_collector->board->handledNotices().size(), 2);
    QTRY_COMPARE(m_shown.stillThere().size(), 0);
}

HIGHRAVEN_TLS_TEST_MAIN(SettledNoticesTest)
#include "tst_settlednotices.moc"
