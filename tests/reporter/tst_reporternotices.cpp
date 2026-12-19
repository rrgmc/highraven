// Reporter's notifications, over the streams of one or two real collectors, with a fake in the
// place of the system that shows them.
#include "../collector/TestServer.h"
#include "FakeNotifier.h"
#include "platform/core/PrivateFiles.h"
#include "reporter/Notices.h"

#include <QSignalSpy>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

NoticeStream::Timing quick()
{
    NoticeStream::Timing timing;
    timing.firstPause = 20ms;
    timing.longestPause = 50ms;
    return timing;
}

Notice notice(const QString &title, const QString &wait, const QString &machine = u"laptop"_s)
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.time = kNoon;
    notice.sessionId = u"claude:"_s + title;
    notice.title = title;
    notice.machine = machine;
    notice.waitEventId = wait;
    return notice;
}

} // namespace

class ReporterNoticesTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void showsWhatComes();
    void aRestartLosesAndRepeatsNothing();
    void eachWaitOnce();
    void onlySomeMachines();
    void leavesOutWhatIsOld();
    void isTurnedOff();
    void worksAtOnceAfterAMove();
    void movesBackAfterASteadyMinute();
    void tellsOfAClick();
    void saysWhatIsWrong();
    void aWrongTokenGetsNothing();
    void noticesOneThatNeverAnswers();
    void withoutANotifier();

private:
    void addCollector(const QString &name);
    void start();
    void startAndWait(); // until it follows the best
    QString from() const { return m_notices->status().value("from"_L1).toString(); }

    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<AppPaths> m_paths;
    ReporterConfig m_config;
    std::vector<std::unique_ptr<TestServer>> m_collectors;
    Shown m_shown;
    std::shared_ptr<FollowedCollector::Time> m_clock =
        std::make_shared<FollowedCollector::Time>(1000s);
    std::unique_ptr<Notices> m_notices;
};

void ReporterNoticesTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
    m_paths = std::make_unique<AppPaths>(m_folder->path());
    QVERIFY(ensurePrivateFolder(m_paths->dataFolder(App::Reporter)));
    m_config = {};
    m_shown.list.clear();
    m_shown.setting = Notifier::Setting::On;
    m_shown.fails = false;
}

void ReporterNoticesTest::cleanup()
{
    m_notices.reset();
    m_collectors.clear();
}

void ReporterNoticesTest::addCollector(const QString &name)
{
    m_collectors.push_back(std::make_unique<TestServer>());
    ReporterConfig::Collector collector;
    collector.name = name;
    collector.address = m_collectors.back()->url({});
    collector.token = kToken;
    m_config.collectors.append(collector);
}

void ReporterNoticesTest::start()
{
    Notices::Options options;
    options.timing = quick();
    options.clock = [clock = m_clock] { return *clock; };
    options.now = [] { return kNoon; };
    m_notices = std::make_unique<Notices>(
        *m_paths, m_config, std::make_unique<FakeNotifier>(m_shown), QString(), options);
    m_notices->start();
}

void ReporterNoticesTest::startAndWait()
{
    start();
    QTRY_COMPARE(from(), m_config.collectors.first().name);
}

void ReporterNoticesTest::showsWhatComes()
{
    addCollector(u"home"_s);
    m_collectors[0]->board->addNotice(notice(u"from before"_s, u"e0"_s));
    startAndWait();
    m_collectors[0]->board->addNotice(notice(u"one"_s, u"e1"_s));
    m_collectors[0]->board->addNotice(notice(u"two"_s, u"e2"_s));
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"two"_s}));
    // As data, for a later look of its own.
    QCOMPARE(m_shown.notices().first().sessionId, u"claude:one"_s);
    QCOMPARE(m_shown.notices().first().kind, u"needs_input"_s);
    QTRY_VERIFY(!m_notices->status().value("last_shown"_L1).toString().isEmpty());
}

// Also what comes while a tray version takes over.
void ReporterNoticesTest::aRestartLosesAndRepeatsNothing()
{
    addCollector(u"home"_s);
    startAndWait();
    m_collectors[0]->board->addNotice(notice(u"one"_s, u"e1"_s));
    QTRY_COMPARE(m_shown.titles().size(), 1);
    m_notices.reset();
    m_collectors[0]->board->addNotice(notice(u"meanwhile"_s, u"e2"_s));
    startAndWait();
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"meanwhile"_s}));
}

void ReporterNoticesTest::eachWaitOnce()
{
    addCollector(u"home"_s);
    startAndWait();
    Board &board = *m_collectors[0]->board;
    board.addNotice(notice(u"one"_s, u"e1"_s));
    board.addNotice(notice(u"one again"_s, u"e1"_s));
    // Without the event's ID, each is of its own.
    board.addNotice(notice(u"two"_s, {}));
    board.addNotice(notice(u"three"_s, {}));
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"two"_s, u"three"_s}));
}

void ReporterNoticesTest::onlySomeMachines()
{
    addCollector(u"home"_s);
    m_config.notifications.machines = {u"Laptop"_s};
    startAndWait();
    Board &board = *m_collectors[0]->board;
    board.addNotice(notice(u"elsewhere"_s, u"e1"_s, u"server"_s));
    board.addNotice(notice(u"here"_s, u"e2"_s, u"laptop"_s));
    QTRY_COMPARE(m_shown.titles(), QStringList{u"here"_s});
}

// After a sleep, the collector tells of the last hour.
void ReporterNoticesTest::leavesOutWhatIsOld()
{
    addCollector(u"home"_s);
    startAndWait();
    Notice old = notice(u"old"_s, u"e1"_s);
    old.time = kNoon - 11min;
    m_collectors[0]->board->addNotice(old);
    m_collectors[0]->board->addNotice(notice(u"new"_s, u"e2"_s));
    QTRY_COMPARE(m_shown.titles(), QStringList{u"new"_s});
}

void ReporterNoticesTest::isTurnedOff()
{
    addCollector(u"home"_s);
    startAndWait();
    QVERIFY(m_notices->isOn());
    QVERIFY(m_notices->setOn(false));
    QCOMPARE(m_notices->status().value("on"_L1), QJsonValue(false));
    m_collectors[0]->board->addNotice(notice(u"while off"_s, u"e1"_s));
    // It stays off after a restart.
    m_notices.reset();
    start();
    QVERIFY(!m_notices->isOn());
    QVERIFY(m_notices->setOn(true));
    QTRY_COMPARE(from(), u"home"_s);
    m_collectors[0]->board->addNotice(notice(u"on again"_s, u"e2"_s));
    QTRY_COMPARE(m_shown.titles(), QStringList{u"on again"_s});
}

// Both collectors have every event, so both tell of every wait, each with numbers of its own.
void ReporterNoticesTest::worksAtOnceAfterAMove()
{
    addCollector(u"home"_s);
    addCollector(u"spare"_s);
    m_collectors[1]->board->addNotice(notice(u"long ago"_s, u"e0"_s)); // other numbers there
    startAndWait();
    QTRY_COMPARE(m_collectors[1]->stream.clientCount(), 1);
    for (const auto &collector : m_collectors)
        collector->board->addNotice(notice(u"one"_s, u"e1"_s));
    QTRY_COMPARE(m_shown.titles(), QStringList{u"one"_s});

    // The spare one is first with this, and the one at home goes before it says it.
    m_collectors[1]->board->addNotice(notice(u"two"_s, u"e2"_s));
    m_collectors[0].reset();
    QTRY_COMPARE(from(), u"spare"_s); // no time has passed on the clock
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"two"_s}));
    m_collectors[1]->board->addNotice(notice(u"three"_s, u"e3"_s));
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"two"_s, u"three"_s}));
}

void ReporterNoticesTest::movesBackAfterASteadyMinute()
{
    addCollector(u"home"_s);
    addCollector(u"spare"_s);
    const quint16 port = m_collectors[0]->server.port();
    startAndWait();
    QTRY_COMPARE(m_collectors[1]->stream.clientCount(), 1);
    m_collectors[0].reset();
    QTRY_COMPARE(from(), u"spare"_s);
    m_collectors[0] = std::make_unique<TestServer>(LiveStream::Timing{}, QTimeZone::UTC, port);
    // Windows takes 2 s to say that a port was closed, and the stream tries again after that.
    QTRY_COMPARE_WITH_TIMEOUT(m_collectors[0]->stream.clientCount(), 1, 30000);
    for (const auto &collector : m_collectors)
        collector->board->addNotice(notice(u"one"_s, u"e1"_s));
    QTRY_COMPARE(m_shown.titles(), QStringList{u"one"_s});
    m_notices->update();
    QCOMPARE(from(), u"spare"_s);
    *m_clock += 61s;
    m_notices->update();
    QCOMPARE(from(), u"home"_s);
    m_collectors[0]->board->addNotice(notice(u"two"_s, u"e2"_s));
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"two"_s}));
}

void ReporterNoticesTest::tellsOfAClick()
{
    addCollector(u"home"_s);
    startAndWait();
    QSignalSpy clicked(m_notices.get(), &Notices::clicked);
    m_shown.click(u"claude:one"_s);
    QTRY_COMPARE(clicked.size(), 1);
    QCOMPARE(clicked.value(0).value(0).toString(), u"claude:one"_s);
}

void ReporterNoticesTest::saysWhatIsWrong()
{
    addCollector(u"home"_s);
    startAndWait();
    m_shown.setting = Notifier::Setting::Off;
    QTRY_COMPARE(m_notices->status().value("system"_L1).toString(), u"off"_s);
    m_shown.fails = true;
    m_collectors[0]->board->addNotice(notice(u"one"_s, u"e1"_s));
    QTRY_COMPARE(m_notices->status().value("last_error"_L1).toString(), u"the system said no"_s);
}

void ReporterNoticesTest::aWrongTokenGetsNothing()
{
    addCollector(u"home"_s);
    m_config.collectors[0].token = u"wrong"_s;
    NoticeStream stream(m_config.collectors[0], quick());
    QSignalSpy reached(&stream, &NoticeStream::reached);
    QSignalSpy failed(&stream, &NoticeStream::failed);
    stream.start({});
    QTRY_VERIFY(failed.size() >= 2); // it tries again
    const QString why = failed.value(0).value(0).toString();
    QVERIFY2(why.contains("401"_L1), qPrintable(why));
    QVERIFY(reached.isEmpty());
}

// On macOS a refused connection looks like this too, so nothing but the time limit ends it.
void ReporterNoticesTest::noticesOneThatNeverAnswers()
{
    QTcpServer silent;
    QVERIFY(silent.listen(QHostAddress::LocalHost, 0));
    ReporterConfig::Collector collector;
    collector.name = u"silent"_s;
    collector.address = QUrl(u"http://127.0.0.1:%1"_s.arg(silent.serverPort()));
    NoticeStream::Timing timing = quick();
    timing.firstAnswer = 50ms;
    NoticeStream stream(collector, timing);
    QSignalSpy failed(&stream, &NoticeStream::failed);
    stream.start({});
    QTRY_VERIFY(failed.size() >= 2);
}

void ReporterNoticesTest::withoutANotifier()
{
    addCollector(u"home"_s);
    m_notices =
        std::make_unique<Notices>(*m_paths, m_config, nullptr, u"a test"_s, Notices::Options());
    m_notices->start();
    QVERIFY(!m_notices->canShow());
    QCOMPARE(m_notices->status().value("why_none"_L1), "a test"_L1);
    QCOMPARE(m_collectors[0]->stream.clientCount(), 0);
}

QTEST_GUILESS_MAIN(ReporterNoticesTest)
#include "tst_reporternotices.moc"
