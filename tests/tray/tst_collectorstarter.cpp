// The collector that the app starts, finds, starts again and stops, with the real programs.
#include "TestCollector.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/channel/StopProgram.h"
#include "platform/core/AppPaths.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/ProcessIdentity.h"
#include "support/Program.h"
#include "support/TestFolder.h"
#include "support/TestLimits.h"
#include "support/TestParts.h"
#include "support/Wait.h" // above the first QTRY_*
#include "tray/CollectorStarter.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSignalSpy>

#include <algorithm>
#include <memory>
#include <vector>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

using State = CollectorStarter::State;
using testing::LeftOver;
using testing::TestStarter;

namespace
{

constexpr int kLimitMs = 60000; // a sanitizer makes every start slow

const QString kCollector = u"highraven-collector"_s;

QString collectorProgram()
{
    return Program(kCollector).process().program();
}

CollectorStarter::Options quickOptions()
{
    CollectorStarter::Options options;
    options.program = collectorProgram();
    options.pauses = {200ms, 400ms, 800ms};
    options.lookEvery = 20ms;
    options.hasService = [] { return false; };
    return options;
}

// What the starter went through, from its signal.
struct Seen {
    State state;
    QString reason;
    std::chrono::milliseconds pause;
};

class Watcher
{
public:
    explicit Watcher(CollectorStarter &starter) : m_starter(starter)
    {
        QObject::connect(&starter, &CollectorStarter::changed, &starter, [this] {
            if (m_seen.empty() || m_seen.back().state != m_starter.state())
                m_seen.push_back({m_starter.state(), m_starter.reason(), m_starter.pause()});
        });
    }

    const std::vector<Seen> &seen() const { return m_seen; }
    std::vector<Seen> waits() const
    {
        std::vector<Seen> waits;
        for (const Seen &one : m_seen) {
            if (one.state == State::Waiting)
                waits.push_back(one);
        }
        return waits;
    }

private:
    CollectorStarter &m_starter;
    std::vector<Seen> m_seen;
};

bool stopAndWait(CollectorStarter &starter, QString *error)
{
    QSignalSpy stopped(&starter, &CollectorStarter::stopped);
    starter.stop();
    if (!stopped.wait(kLimitMs) && stopped.isEmpty())
        return false;
    *error = stopped.first().first().toString();
    return true;
}

bool isClosedProperly(const AppPaths &paths)
{
    const QDir folder(paths.dataFolder(App::Collector));
    return folder.exists(u"collector.db"_s) && !folder.exists(u"collector.db-wal"_s);
}

void writeConfig(const AppPaths &paths, const QByteArray &content)
{
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Collector)));
    QFile file(paths.configFile(App::Collector));
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(content);
}

// How a test ends before its time.
enum class End { Asked, Killed, Crashed };

bool endAs(Program &test, End end)
{
    switch (end) {
    case End::Asked:
        return test.stop();
    case End::Killed:
        return test.kill();
    case End::Crashed:
        return test.crash();
    }
    return false;
}

// The number that follows `word` in what the stand-in for the app said, or 0.
qint64 idAfter(const QByteArray &word, const QByteArray &said)
{
    const qsizetype at = said.indexOf(word);
    return at < 0 ? 0 : said.mid(at + word.size()).split('\n').first().trimmed().toLongLong();
}

bool hasThreadSanitizer()
{
#ifdef __SANITIZE_THREAD__ // GCC
    return true;
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
    return true;
#else
    return false;
#endif
#else
    return false;
#endif
}

} // namespace

class CollectorStarterTest : public QObject
{
    Q_OBJECT

private slots:
    void startsAndStops();
    void startsAKilledCollectorAgain();
    void waitsLongerEachTime();
    void beginsAnewAfterACalm();
    void usesOneThatRuns();
    void startsOneWhenTheFoundOneEnds();
    void outlivesTheAppThatIsKilled();
    void endsWithATestThatRunsOutOfTime();
    void endsHoweverItsTestEnds_data();
    void endsHoweverItsTestEnds();
    void leavesAServiceAlone();
    void saysWhenTheProgramIsMissing();
    void stopsOnItsEnd();
    void stopsAtASignOut();
    void stopsOneThatStillStartsAtASignOut();
    void stopsAFoundOneAtASignOut();
    void endsOneThatTakesTooLongAtASignOut();
};

void CollectorStarterTest::startsAndStops()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    TestStarter starter(paths, quickOptions());
    QCOMPARE(starter.state(), State::Off);

    starter.start();
    QCOMPARE(starter.state(), State::Starting);
    QTRY_COMPARE_WITH_TIMEOUT(starter.state(), State::Running, kLimitMs);
    QVERIFY(starter.processId() != 0);
    QCOMPARE(starter.status().value("pid"_L1).toInteger(), starter.processId());
    QCOMPARE(starter.status().value("tray"_L1), QJsonValue(false));
    QCOMPARE(starter.otherMachines().value_or(-1), 0);
    QVERIFY(isProgramRunning(paths, App::Collector));

    QString error;
    QVERIFY(stopAndWait(starter, &error));
    QCOMPARE(error, QString());
    QCOMPARE(starter.state(), State::Off);
    QCOMPARE(starter.processId(), 0);
    QVERIFY(!isProgramRunning(paths, App::Collector));
    QVERIFY(isClosedProperly(paths));

    // And again.
    starter.start();
    QTRY_COMPARE_WITH_TIMEOUT(starter.state(), State::Running, kLimitMs);
    QVERIFY(stopAndWait(starter, &error));
    QCOMPARE(error, QString());
}

void CollectorStarterTest::startsAKilledCollectorAgain()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    TestStarter starter(paths, quickOptions());
    const Watcher watcher(starter);
    starter.start();
    QTRY_COMPARE_WITH_TIMEOUT(starter.state(), State::Running, kLimitMs);

    std::vector<std::chrono::milliseconds> pauses;
    for (int round = 0; round < 2; ++round) {
        const qint64 before = starter.processId();
        QVERIFY(killProcess(before));
        QTRY_COMPARE_WITH_TIMEOUT(watcher.waits().size(), std::size_t(round + 1), kLimitMs);
        const Seen wait = watcher.waits().back();
        QVERIFY2(wait.reason.startsWith("it "_L1), qPrintable(wait.reason));
        pauses.push_back(wait.pause);
        QTRY_VERIFY_WITH_TIMEOUT(starter.state() == State::Running && starter.processId() != before,
                                 kLimitMs);
    }
    QCOMPARE(pauses, (std::vector<std::chrono::milliseconds>{200ms, 400ms}));

    QString error;
    QVERIFY(stopAndWait(starter, &error));
    QCOMPARE(error, QString());
    QVERIFY(isClosedProperly(paths));
}

// As the Windows service: a start that fails counts, such as with a wrong config.json.
void CollectorStarterTest::waitsLongerEachTime()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    writeConfig(paths, "{\"rules\": ");
    TestStarter starter(paths, quickOptions());
    const Watcher watcher(starter);
    starter.start();
    QTRY_COMPARE_WITH_TIMEOUT(watcher.waits().size(), std::size_t(4), kLimitMs);
    std::vector<std::chrono::milliseconds> pauses;
    for (const Seen &wait : watcher.waits()) {
        // Its own message.
        QVERIFY2(wait.reason.contains("config.json"_L1), qPrintable(wait.reason));
        pauses.push_back(wait.pause);
    }
    QCOMPARE(pauses, (std::vector<std::chrono::milliseconds>{200ms, 400ms, 800ms, 800ms}));
    for (const Seen &one : watcher.seen())
        QVERIFY(one.state != State::Running);
    QVERIFY(!isProgramRunning(paths, App::Collector));

    // Put right, it is found at the next start.
    QVERIFY(QFile::remove(paths.configFile(App::Collector)));
    QTRY_COMPARE_WITH_TIMEOUT(starter.state(), State::Running, kLimitMs);
    QCOMPARE(starter.reason(), QString());
    QString error;
    QVERIFY(stopAndWait(starter, &error));
}

void CollectorStarterTest::beginsAnewAfterACalm()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    writeConfig(paths, "{\"rules\": ");
    CollectorStarter::Options options = quickOptions();
    options.calm = 0ms;
    TestStarter starter(paths, options);
    const Watcher watcher(starter);
    starter.start();
    QTRY_COMPARE_WITH_TIMEOUT(watcher.waits().size(), std::size_t(3), kLimitMs);
    for (const Seen &wait : watcher.waits())
        QCOMPARE(wait.pause, 200ms);
    QString error;
    QVERIFY(stopAndWait(starter, &error));
    QCOMPARE(starter.state(), State::Off);
}

// Such as one started in a terminal.
void CollectorStarterTest::usesOneThatRuns()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    Program collector(kCollector, {u"--data"_s, folder.path(), u"run"_s, u"storing"_s});
    collector.start();
    QVERIFY2(collector.waitForOutput("running for"), collector.errorOutput().constData());

    TestStarter starter(paths, quickOptions());
    starter.start();
    QCOMPARE(starter.state(), State::Found);
    QTRY_COMPARE_WITH_TIMEOUT(starter.processId(), collector.process().processId(), kLimitMs);
    QCOMPARE(starter.otherMachines().value_or(-1), 0);
    starter.refresh();
    QCOMPARE(starter.state(), State::Found);

    // Stopping the app stops it too.
    QString error;
    QVERIFY(stopAndWait(starter, &error));
    QCOMPARE(error, QString());
    QCOMPARE(starter.state(), State::Off);
    QVERIFY(collector.process().state() == QProcess::NotRunning ||
            collector.process().waitForFinished(kLimitMs));
    QCOMPARE(collector.process().exitStatus(), QProcess::NormalExit);
    QCOMPARE(collector.process().exitCode(), 0);
    QVERIFY(isClosedProperly(paths));
}

void CollectorStarterTest::startsOneWhenTheFoundOneEnds()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    Program collector(kCollector, {u"--data"_s, folder.path(), u"run"_s, u"storing"_s});
    collector.start();
    QVERIFY2(collector.waitForOutput("running for"), collector.errorOutput().constData());

    TestStarter starter(paths, quickOptions());
    const Watcher watcher(starter);
    starter.start();
    QTRY_COMPARE_WITH_TIMEOUT(starter.processId(), collector.process().processId(), kLimitMs);
    QVERIFY(collector.stop());
    QTRY_COMPARE_WITH_TIMEOUT(starter.state(), State::Running, kLimitMs);
    QVERIFY(starter.processId() != collector.process().processId());
    QCOMPARE(watcher.waits().size(), std::size_t(1));
    QCOMPARE(watcher.waits().front().reason, u"it ended"_s);

    QString error;
    QVERIFY(stopAndWait(starter, &error));
    QCOMPARE(error, QString());
}

// The collector goes on, and the next start finds it.
void CollectorStarterTest::outlivesTheAppThatIsKilled()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    Program app(QString(), {u"app"_s, folder.path(), collectorProgram()});
    app.process().setProgram(QStringLiteral(HIGHRAVEN_STARTER_APP));
    app.start();
    // From its start on, as this test can run out of time before it answers.
    QVERIFY2(app.waitForOutput("\n"), app.errorOutput().constData());
    const qint64 id = idAfter("started ", app.output());
    QVERIFY(id != 0);
    testing::endWithTheTest(id);
    QVERIFY2(app.waitForOutput("running "), app.errorOutput().constData());

    QVERIFY(app.kill());
    const auto status = askProgram(paths, App::Collector, {{"do"_L1, "status"_L1}}, 30s);
    QVERIFY(status);
    QCOMPARE(status->value("pid"_L1).toInteger(), id);

    TestStarter starter(paths, quickOptions());
    starter.start();
    QCOMPARE(starter.state(), State::Found);
    QTRY_COMPARE_WITH_TIMEOUT(starter.processId(), id, kLimitMs);
    QString error;
    QVERIFY(stopAndWait(starter, &error));
    QCOMPARE(error, QString());
    QVERIFY(!isProgramRunning(paths, App::Collector));
    testing::forgetProgram(id);
    QVERIFY(isClosedProperly(paths));
}

// Of the tests themselves: one that runs out of time exits without its destructors, and the
// collector that it started would run on for good.
void CollectorStarterTest::endsWithATestThatRunsOutOfTime()
{
    const TestFolder folder;
    const LeftOver left{AppPaths(folder.path())};
    Program test(QString(), {u"test"_s, folder.path(), collectorProgram()});
    test.process().setProgram(QStringLiteral(HIGHRAVEN_STARTER_APP));
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    // Time enough to start it on a busy machine.
    environment.insert(u"HIGHRAVEN_TEST_LIMIT"_s,
                       QString::number(std::max(1, int(5 * testing::timeScale()))));
    test.process().setProcessEnvironment(environment);
    test.start();
    QVERIFY2(test.waitForOutput("\n"), test.errorOutput().constData());
    const qint64 id = idAfter("started ", test.output());
    QVERIFY(id != 0);
    QVERIFY(test.process().state() == QProcess::NotRunning ||
            test.process().waitForFinished(testing::waitLimitMs()));
    const QByteArray said = test.errorOutput();
    QVERIFY2(said.contains("Ended 1 programs"), said.constData());
    QTRY_VERIFY_WITH_TIMEOUT(lookAtProcess(id).state != ProcessState::Running, kLimitMs);
}

void CollectorStarterTest::endsHoweverItsTestEnds_data()
{
    QTest::addColumn<End>("end");
    QTest::addColumn<bool>("answers");
    QTest::newRow("asked to stop at once") << End::Asked << false;
    QTest::newRow("asked to stop later") << End::Asked << true;
    QTest::newRow("killed at once") << End::Killed << false;
    QTest::newRow("killed later") << End::Killed << true;
    QTest::newRow("crashed at once") << End::Crashed << false;
    QTest::newRow("crashed later") << End::Crashed << true;
}

// The same for a test that is stopped from outside, or that crashes: it has no time to end
// anything. Its collector has only just started then, or answers already.
void CollectorStarterTest::endsHoweverItsTestEnds()
{
    QFETCH(End, end);
    QFETCH(bool, answers);
    const TestFolder folder;
    const LeftOver left{AppPaths(folder.path())};
    Program test(QString(), {u"test"_s, folder.path(), collectorProgram()});
    test.process().setProgram(QStringLiteral(HIGHRAVEN_STARTER_APP));
    test.start();
    QVERIFY2(test.waitForOutput(answers ? "running " : "\n"), test.errorOutput().constData());
    const qint64 id = idAfter("started ", test.output());
    QVERIFY(id != 0);

    QVERIFY(endAs(test, end));
    QTRY_VERIFY_WITH_TIMEOUT(lookAtProcess(id).state != ProcessState::Running, kLimitMs);
}

void CollectorStarterTest::leavesAServiceAlone()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    CollectorStarter::Options options = quickOptions();
    options.hasService = [] { return true; };
    TestStarter starter(paths, options);
    starter.start();
    QCOMPARE(starter.state(), State::Service);
    QVERIFY(testing::staysFalse([&] { return starter.state() != State::Service; }, 300ms));
    QCOMPARE(starter.state(), State::Service);
    QVERIFY(!isProgramRunning(paths, App::Collector));

    QString error;
    QVERIFY(stopAndWait(starter, &error));
    QCOMPARE(error, QString());
    QCOMPARE(starter.state(), State::Off);
}

void CollectorStarterTest::saysWhenTheProgramIsMissing()
{
    if (hasThreadSanitizer())
        QSKIP("QProcess hangs on a program that is missing (docs/platforms.md)");
    const TestFolder folder;
    CollectorStarter::Options options = quickOptions();
    options.program = folder.filePath(u"nothing"_s);
    TestStarter starter(AppPaths(folder.path()), options);
    starter.start();
    QTRY_COMPARE_WITH_TIMEOUT(starter.state(), State::Waiting, kLimitMs);
    QVERIFY2(starter.reason().startsWith("cannot start "_L1), qPrintable(starter.reason()));
    QCOMPARE(starter.pause(), 200ms);
    QString error;
    QVERIFY(stopAndWait(starter, &error));
    QCOMPARE(starter.state(), State::Off);
}

// The app forgot to stop it: it is not left to QProcess, which would end it the hard way.
void CollectorStarterTest::stopsOnItsEnd()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    {
        TestStarter starter(paths, quickOptions());
        starter.start();
        QTRY_COMPARE_WITH_TIMEOUT(starter.state(), State::Running, kLimitMs);
    }
    QVERIFY(!isProgramRunning(paths, App::Collector));
    QVERIFY(isClosedProperly(paths));
}

// From QGuiApplication::commitDataRequest or aboutToQuit, where events may not be handled.
void CollectorStarterTest::stopsAtASignOut()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    TestStarter starter(paths, quickOptions());
    QSignalSpy stopped(&starter, &CollectorStarter::stopped);
    starter.start();
    QTRY_COMPARE_WITH_TIMEOUT(starter.state(), State::Running, kLimitMs);
    QVERIFY(starter.stopNow(30s));
    QCOMPARE(starter.state(), State::Off);
    QVERIFY(!isProgramRunning(paths, App::Collector));
    QVERIFY(isClosedProperly(paths));
    QVERIFY(testing::staysFalse(
        [&] { return !stopped.isEmpty() || starter.state() != State::Off; }, 100ms));
    QCOMPARE(stopped.size(), 0);
    QCOMPARE(starter.state(), State::Off);

    // Also while it waits to start again, and at once.
    writeConfig(paths, "{\"rules\": ");
    CollectorStarter::Options options = quickOptions();
    options.pauses = {std::chrono::minutes(5)};
    TestStarter waiting(paths, options);
    waiting.start();
    QTRY_COMPARE_WITH_TIMEOUT(waiting.state(), State::Waiting, kLimitMs);
    QVERIFY(waiting.stopNow(30s));
    QCOMPARE(waiting.state(), State::Off);
}

// It has its lock, and opened its database, before it listens: it is asked until it does.
void CollectorStarterTest::stopsOneThatStillStartsAtASignOut()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    TestStarter starter(paths, quickOptions());
    starter.start();
    QTRY_VERIFY_WITH_TIMEOUT(isProgramRunning(paths, App::Collector), kLimitMs);
    QVERIFY(starter.stopNow(30s));
    QVERIFY(!isProgramRunning(paths, App::Collector));
    QVERIFY(isClosedProperly(paths));
}

void CollectorStarterTest::stopsAFoundOneAtASignOut()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    Program collector(kCollector, {u"--data"_s, folder.path(), u"run"_s, u"storing"_s});
    collector.start();
    QVERIFY2(collector.waitForOutput("running for"), collector.errorOutput().constData());
    TestStarter starter(paths, quickOptions());
    starter.start();
    QCOMPARE(starter.state(), State::Found);
    QVERIFY(starter.stopNow(30s));
    QCOMPARE(starter.state(), State::Off);
    QVERIFY(collector.process().state() == QProcess::NotRunning ||
            collector.process().waitForFinished(kLimitMs));
    QCOMPARE(collector.process().exitCode(), 0);
    QVERIFY(isClosedProperly(paths));
}

// A collector that is killed loses nothing: the next start reads its database's log.
void CollectorStarterTest::endsOneThatTakesTooLongAtASignOut()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const LeftOver left{paths};
    {
        TestStarter starter(paths, quickOptions());
        starter.start();
        QTRY_COMPARE_WITH_TIMEOUT(starter.state(), State::Running, kLimitMs);
        QVERIFY(starter.stopNow(0ms));
        QCOMPARE(starter.state(), State::Off);
        QVERIFY(!isProgramRunning(paths, App::Collector));
    }
    TestStarter again(paths, quickOptions());
    again.start();
    QTRY_COMPARE_WITH_TIMEOUT(again.state(), State::Running, kLimitMs);
    QVERIFY(again.stopNow(30s));
    QVERIFY(isClosedProperly(paths));
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    CollectorStarterTest test;
    return QTest::qExec(&test,
                        testing::withPart(CollectorStarterTest::staticMetaObject, app.arguments()));
}
#include "tst_collectorstarter.moc"
