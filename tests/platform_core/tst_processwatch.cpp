// Noticing the end of processes, with real ones: copies of this test that wait for nothing.
#include "platform/core/ProcessWatch.h"
#include "support/Wait.h"

#include <QCoreApplication>
#include <QOperatingSystemVersion>
#include <QProcess>
#include <QSignalSpy>

#include <cstdio>
#include <memory>
#include <vector>

using namespace highraven;
using namespace std::chrono_literals;

namespace
{

constexpr char kStay[] = "--stay";
// For an end to be noticed on a busy computer, also where it has to be looked for.
constexpr auto kLong = 60s;

// Runs until it is killed, or this test is gone.
class Sleeper
{
public:
    Sleeper()
    {
        m_process.start(QCoreApplication::applicationFilePath(), {QString::fromLatin1(kStay)});
    }
    ~Sleeper() { kill(); }

    ProcessIdentity identity()
    {
        if (!m_process.waitForStarted(60000))
            return {};
        const qint64 id = m_process.processId();
        return {id, lookAtProcess(id).started, processPlace()};
    }
    void kill()
    {
        m_process.kill();
        m_process.waitForFinished(60000);
    }

private:
    QProcess m_process;
};

} // namespace

class ProcessWatchTest : public QObject
{
    Q_OBJECT

private slots:
    void tellsProcessesApart();
    void whatCannotBeSeenIsNotGone();
    void saysWhenOneEnds();
    void aProcessThatWasGoneBefore();
    void severalAtOnce();
    void nothingOfAForgottenOne();
};

void ProcessWatchTest::tellsProcessesApart()
{
    Sleeper sleeper;
    const ProcessIdentity process = sleeper.identity();
    QVERIFY(!process.started.isEmpty());
    QCOMPARE(stateOf(process), ProcessState::Running);
    QCOMPARE(lookAtProcess(process.id).started, process.started); // each time

    ProcessIdentity earlier = process;
    earlier.started.prepend(u'1');
    QCOMPARE(stateOf(earlier), ProcessState::Gone); // its ID went to another one
    sleeper.kill();
    QCOMPARE(stateOf(process), ProcessState::Gone);
}

void ProcessWatchTest::whatCannotBeSeenIsNotGone()
{
    ProcessIdentity process{QCoreApplication::applicationPid(), {}, processPlace()};
    QCOMPARE(stateOf(process), ProcessState::Unknown); // which one is not said
    process.started = lookAtProcess(process.id).started;
    QCOMPARE(stateOf(process), ProcessState::Running);
    process.place += QStringLiteral(" elsewhere");
    QCOMPARE(stateOf(process), ProcessState::Unknown);
    process.started.prepend(u'1');
    QCOMPARE(stateOf(process), ProcessState::Unknown);

    // The system's own, which may belong to somebody else.
    const bool isWindows =
        QOperatingSystemVersion::currentType() == QOperatingSystemVersion::Windows;
    QVERIFY(lookAtProcess(isWindows ? 4 : 1).state != ProcessState::Gone);
}

void ProcessWatchTest::saysWhenOneEnds()
{
    Sleeper sleeper;
    const ProcessIdentity process = sleeper.identity();
    const auto watch = systemProcessWatch();
    const QSignalSpy ended(watch.get(), &ProcessWatch::ended);
    watch->watch(process);
    QCoreApplication::processEvents(); // its first look
    QCOMPARE(ended.size(), 0);
    const QDateTime before = QDateTime::currentDateTimeUtc();
    sleeper.kill();
    QTRY_COMPARE_WITH_TIMEOUT(ended.size(), 1, kLong);
    QCOMPARE(ended[0][0].value<ProcessIdentity>(), process);
    const QDateTime at = ended[0][1].toDateTime();
    QVERIFY(at >= before.addMSecs(-50)); // the system's clock ticks every 16 ms on Windows
    QVERIFY(at <= QDateTime::currentDateTimeUtc().addMSecs(50));
}

void ProcessWatchTest::aProcessThatWasGoneBefore()
{
    Sleeper sleeper;
    const ProcessIdentity process = sleeper.identity();
    sleeper.kill();
    const auto watch = systemProcessWatch();
    const QSignalSpy ended(watch.get(), &ProcessWatch::ended);
    watch->watch(process);
    QCOMPARE(ended.size(), 0); // never at once
    QTRY_COMPARE(ended.size(), 1);
    QVERIFY(!ended[0][1].toDateTime().isValid()); // nobody knows when
}

void ProcessWatchTest::severalAtOnce()
{
    std::vector<std::unique_ptr<Sleeper>> sleepers;
    const auto watch = systemProcessWatch();
    const QSignalSpy ended(watch.get(), &ProcessWatch::ended);
    QList<ProcessIdentity> processes;
    for (int i = 0; i < 8; ++i) {
        sleepers.push_back(std::make_unique<Sleeper>());
        processes.append(sleepers.back()->identity());
        watch->watch(processes.back());
        watch->watch(processes.back()); // once all the same
    }
    for (size_t i = 0; i < 8; i += 2)
        sleepers[i]->kill();
    QTRY_COMPARE_WITH_TIMEOUT(ended.size(), 4, kLong);
    for (const QList<QVariant> &end : ended)
        QCOMPARE(processes.indexOf(end[0].value<ProcessIdentity>()) % 2, 0);
    sleepers.clear();
    QTRY_COMPARE_WITH_TIMEOUT(ended.size(), 8, kLong);
}

void ProcessWatchTest::nothingOfAForgottenOne()
{
    Sleeper forgotten;
    Sleeper other;
    const ProcessIdentity first = forgotten.identity();
    const ProcessIdentity second = other.identity();
    const auto watch = systemProcessWatch();
    const QSignalSpy ended(watch.get(), &ProcessWatch::ended);
    watch->watch(first);
    watch->watch(second);
    QCoreApplication::processEvents();
    watch->forget(first);
    forgotten.kill();
    other.kill();
    QTRY_COMPARE_WITH_TIMEOUT(ended.size(), 1, kLong);
    QCOMPARE(ended[0][0].value<ProcessIdentity>(), second);
}

int main(int argc, char *argv[])
{
    if (argc == 2 && qstrcmp(argv[1], kStay) == 0) {
        while (std::getchar() != EOF) {
        }
        return 0;
    }
    QCoreApplication application(argc, argv);
    ProcessWatchTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_processwatch.moc"
