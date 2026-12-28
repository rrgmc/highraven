// The whole way: the collector tells of a question, this computer shows it, and takes it away once
// the session of the UI's copy says that it was answered.
#include "../collector/TestServer.h"
#include "../notices/FakeNotifier.h"
#include "InMemoryPanels.h"
#include "notices/Notices.h"
#include "paired/CollectorWatch.h"
#include "secure/TestTls.h"
#include "support/Wait.h"
#include "ui/SettledNotices.h"
#include "ui/data/CollectorData.h"
#include "ui/data/PairedChoice.h"

#include <QDesktopServices>
#include <QUrl>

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
    void aReportIsNoAnswer();
    void anAnswerWhileThisProgramWasClosed();
    void aSessionPutAway();
    void aNoticeBeforeItsSession();
    void aSessionThatIsOpened();
    void aFinishedTurnThatIsOpened();
    void offersToOpenTheSession();

public slots:
    void open(const QUrl &url) { m_opened << url; } // in place of the browser

private:
    // The windows get their sessions from `copy`, when there is one, in place of the collector.
    void start(Board *copy = nullptr);
    void stop();
    void ask(Script &session, Time time);
    static NoticeRules rules();

    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<TestServer> m_collector;
    Shown m_shown;
    QList<QUrl> m_opened;
    std::unique_ptr<PairedChoice> m_choice;
    std::unique_ptr<Notices> m_notices;
    std::unique_ptr<CollectorData> m_data;
    std::unique_ptr<SettledNotices> m_settled;
};

NoticeRules SettledNoticesTest::rules()
{
    NoticeRules rules;
    rules.computers = NoticeRules::Computers::All;
    return rules;
}

void SettledNoticesTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
    m_collector =
        std::make_unique<TestServer>(LiveStream::Timing{}, QTimeZone::UTC, QtHttpServer::Limits{},
                                     quint16(0), TestServer::identity(), rules());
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
    m_shown.actions.clear();
    m_shown.withdrawn.clear();
    start();
}

void SettledNoticesTest::cleanup()
{
    stop();
    m_collector.reset();
}

void SettledNoticesTest::start(Board *copy)
{
    stop(); // Qt calls no cleanup() after an init() that failed
    const AppPaths paths(m_folder->path());
    m_choice = std::make_unique<PairedChoice>(
        paths, CollectorLink::Timing{
                   .lookEvery = 1s, .firstPause = 20ms, .lastPause = 50ms, .searchFor = 50ms});
    Notices::Options options;
    options.now = [] { return kNoon; };
    m_notices = std::make_unique<Notices>(
        paths, *m_choice->watch(), std::make_unique<FakeNotifier>(m_shown), QString(), options);
    if (copy) {
        const QString address = u"127.0.0.1:%1"_s.arg(m_collector->server.port());
        m_data = std::make_unique<CollectorData>(
            *m_choice, std::make_unique<InMemoryCollectorClient>(
                           *m_choice, *copy, InMemoryClientOptions{.place = address}));
    } else {
        m_data = std::make_unique<CollectorData>(*m_choice);
    }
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

void SettledNoticesTest::aReportIsNoAnswer()
{
    Script session(u"s1"_s);
    ask(session, kNoon);
    QTRY_COMPARE(m_shown.stillThere().size(), 1);
    QTRY_VERIFY(m_data->find(session.key()));
    Board &board = *m_collector->board;
    board.apply({session.reportTurn(kNoon + 4min)});
    QTRY_COMPARE(m_data->find(session.key())->session.state, SessionState::Working);
    QVERIFY(staysFalse([this] { return m_shown.stillThere().isEmpty(); }, 200ms));
    board.apply({session.question(kNoon + 5min, u"Which one?"_s)});
    m_collector->board.setTime(kNoon + 8min);
    board.tick();
    QTRY_COMPARE(m_data->find(session.key())->session.state, SessionState::NeedsInput);
    QVERIFY(staysFalse([this] { return m_shown.notices().size() != 1; }, 200ms));
    QCOMPARE(m_shown.stillThere().size(), 1);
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

// Each comes over a stream of its own, so the notice can be there first. What the windows know of
// its session is then too old to say that its matter is settled.
void SettledNoticesTest::aNoticeBeforeItsSession()
{
    TestBoard copy({}, QTimeZone::UTC, rules());
    start(&*copy);
    Script unknown(u"s1"_s);
    Script working(u"s2"_s);
    const QList<Event> known{working.turn(kNoon)};
    const QList<Event> news{unknown.turn(kNoon), unknown.question(kNoon, u"Which one?"_s),
                            working.question(kNoon, u"Which one?"_s)};
    copy->apply(known);
    QTRY_VERIFY(m_data->find(working.key()));

    m_collector->board->apply(known);
    m_collector->board->apply(news);
    m_collector->board.setTime(kNoon + 1min);
    m_collector->board->tick();
    QTRY_COMPARE(m_shown.stillThere().size(), 2);
    QVERIFY(staysFalse([this] { return m_shown.stillThere().size() != 2; }, 200ms));

    // The sessions come, then the notices, and nothing is settled yet.
    copy->apply(news);
    QCOMPARE(m_data->find(working.key())->session.state, SessionState::NeedsInput);
    copy.setTime(kNoon + 1min);
    copy->tick();
    QCOMPARE(m_data->upToNotice(), m_collector->board->newestNoticeId());
    QVERIFY(staysFalse([this] { return m_shown.stillThere().size() != 2; }, 200ms));
    copy->apply({working.turn(kNoon + 2min)});
    QTRY_COMPARE(m_shown.stillThere().size(), 1);
    QCOMPARE(m_shown.withdrawn.size(), 1);

    // An answer that comes together with the question, before the notice that it settles.
    Script answered(u"s3"_s);
    ask(answered, kNoon + 3min);
    QTRY_COMPARE(m_shown.stillThere().size(), 2);
    copy->apply({answered.turn(kNoon + 3min)});
    QVERIFY(staysFalse([this] { return m_shown.stillThere().size() != 2; }, 200ms));
    emit m_data->client().noticeSent(m_shown.notices().last());
    QTRY_COMPARE(m_shown.stillThere().size(), 1);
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

// It has no notice, and is told all the same: its title is bold until then.
void SettledNoticesTest::aFinishedTurnThatIsOpened()
{
    Script session(u"s1"_s);
    m_collector->board->apply({session.turn(kNoon), session.turnEnd(kNoon + 1min)});
    m_collector->board.setTime(kNoon + 2min);
    m_collector->board->tick();
    QTRY_VERIFY(m_data->find(session.key()) && m_data->find(session.key())->session.isUnseen());
    QVERIFY(m_shown.notices().isEmpty());
    emit m_data->sessionOpened(session.key());
    QTRY_VERIFY(!m_data->find(session.key())->session.isUnseen());
}

// By what the button in the details opens. A page needs no program of the computer.
void SettledNoticesTest::offersToOpenTheSession()
{
    const QString page = u"https://claude.ai/code/session_1"_s;
    Script first(u"s1"_s);
    Script second(u"s2"_s);
    Event turn = first.turn(kNoon);
    turn.open = OpenLinks{.web = page, .app = {}, .local = {}};
    m_collector->board->apply({turn, second.turn(kNoon)});
    QTRY_VERIFY(m_data->find(first.key()) && m_data->find(second.key()));
    ask(second, kNoon + 1min);
    QTRY_COMPARE(m_shown.stillThere().size(), 1);
    QVERIFY(m_shown.actions.last().isEmpty()); // it has no link
    m_collector->board->apply({first.question(kNoon + 3min, u"Which one?"_s)});
    m_collector->board.setTime(kNoon + 4min);
    m_collector->board->tick();
    QTRY_COMPARE(m_shown.stillThere().size(), 2);
    const NoticeAction action = m_shown.actions.last();
    QCOMPARE(action, (NoticeAction{u"Open in Claude"_s, page}));

    QDesktopServices::setUrlHandler(u"https"_s, this, "open");
    m_shown.act(first.key(), action.link);
    QTRY_COMPARE(m_opened, QList<QUrl>{QUrl(page)});
    QDesktopServices::unsetUrlHandler(u"https"_s);
    // As with any other way to open it, its notification goes.
    QTRY_COMPARE(m_shown.stillThere().size(), 1);
}

HIGHRAVEN_TLS_TEST_MAIN(SettledNoticesTest)
#include "tst_settlednotices.moc"
