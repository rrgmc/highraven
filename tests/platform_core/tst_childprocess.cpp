// Runs this same program as the child, with one of the words below.
#include "platform/core/ChildProcess.h"
#include "support/TestGuard.h"
#include "support/Wait.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef __SANITIZE_THREAD__ // GCC
#define HIGHRAVEN_THREAD_SANITIZER 1
#elif defined(__has_feature) // Clang
#if __has_feature(thread_sanitizer)
#define HIGHRAVEN_THREAD_SANITIZER 1
#endif
#endif

using namespace highraven;
using namespace std::chrono_literals;
using End = ChildResult::End;

namespace
{

ChildCommand child(const QStringList &arguments)
{
    ChildCommand command;
    command.program = QCoreApplication::applicationFilePath();
    command.arguments = QStringList{QStringLiteral("--child")} + arguments;
    command.limit = 30s;
    return command;
}

// The child's side. It never comes back.
[[noreturn]] void runAsChild(int argc, char *argv[])
{
    const QString what = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString();
    if (what == u"echo") { // stdin to stdout, the folder and a variable to stderr
        char buffer[4096];
        while (const std::size_t size = std::fread(buffer, 1, sizeof buffer, stdin))
            std::fwrite(buffer, 1, size, stdout);
        std::fprintf(stderr, "%s|%s", qPrintable(QDir::currentPath()),
                     qgetenv("CHILD_TEST").constData());
        std::exit(3);
    }
    // Answers the first line after a moment, and then says whether its stdin has ended already.
    if (what == u"answer") {
        while (std::getchar() != '\n')
            ;
        std::puts("thinking");
        std::fflush(stdout);
        QThread::msleep(100);
        std::puts("answer");
        std::fflush(stdout);
        std::exit(std::getchar() == EOF ? 0 : 4);
    }
    if (what == u"much") {
        for (int i = 0; i < 1000; ++i)
            std::puts("0123456789012345678901234567890123456789012345678901234567890123456789");
        std::exit(0);
    }
    // A child of its own, then stays, or ends at once with "leave".
    if (what == u"tree" || what == u"leave") {
        // Never deleted, so that it goes on when this process ends. Not a detached one: that has a
        // session of its own on POSIX, which nothing here could follow.
        static auto *const grandchild = new QProcess;
        grandchild->setStandardOutputFile(QProcess::nullDevice());
        grandchild->setStandardErrorFile(QProcess::nullDevice());
        grandchild->start(
            QString::fromLocal8Bit(argv[0]),
            {QStringLiteral("--child"), QStringLiteral("beat"), QString::fromLocal8Bit(argv[3])});
        QFile beat(QString::fromLocal8Bit(argv[3]));
        while (!beat.exists())
            QThread::msleep(10);
        if (what == u"leave")
            std::_Exit(0);
    }
    // Shows for as long as it lives that it does, at most a minute.
    QFile beat(argc > 3 ? QString::fromLocal8Bit(argv[3]) : QString());
    const bool beats = what == u"beat" && beat.open(QIODevice::WriteOnly | QIODevice::Unbuffered);
    for (int i = 0; i < 6000; ++i) {
        if (beats)
            beat.write(".");
        QThread::msleep(10);
    }
    std::exit(0);
}

// Whether the file stops growing.
bool stopsGrowing(const QString &file)
{
    for (int i = 0; i < 50; ++i) {
        const qint64 before = QFile(file).size();
        QThread::msleep(100);
        if (QFile(file).size() == before)
            return true;
    }
    return false;
}

// Runs a command in one of the two ways, which must give the same.
ChildResult run(const ChildCommand &command, bool blocking)
{
    if (blocking)
        return runChild(command);
    ChildProcess process;
    ChildResult result;
    bool done = false;
    QObject::connect(&process, &ChildProcess::finished, &process, [&](const ChildResult &given) {
        result = given;
        done = true;
    });
    process.start(command);
    if (!process.isRunning() || !testing::waitUntil([&] { return done; }, 60s))
        qFatal("the command never ended");
    return result;
}

// All that is known of a run, for the message of a failed check.
QByteArray describe(const ChildResult &result)
{
    constexpr const char *kEnds[] = {"exited", "crashed", "timed out", "canceled", "not started"};
    return QByteArray(kEnds[static_cast<int>(result.end)]) + ", exit code " +
           QByteArray::number(result.exitCode) + ", output \"" + result.output.left(200) +
           "\", error output \"" + result.errorOutput.left(200) + '"';
}

} // namespace

class ChildProcessTest : public QObject
{
    Q_OBJECT

private slots:
    void givesInputFolderAndEnvironment_data();
    void givesInputFolderAndEnvironment();
    void keepsItsInputOpen_data();
    void keepsItsInputOpen();
    void keepsALimitedOutput_data();
    void keepsALimitedOutput();
    void saysWhenItDidNotStart_data();
    void saysWhenItDidNotStart();
    void endsTheWholeTreeAtTheLimit_data();
    void endsTheWholeTreeAtTheLimit();
    void leavesNothingBehind_data();
    void leavesNothingBehind();
    void endsTheRestAsSoonAsTheChildHasEnded();
    void cancels();
    void cancelsBeforeItsStartIsSeen_data();
    void cancelsBeforeItsStartIsSeen();
    void endsWithItsOwner();
    void runsAgain();

private:
    void bothWays()
    {
        QTest::addColumn<bool>("blocking");
        QTest::newRow("blocking") << true;
        QTest::newRow("with an event loop") << false;
    }
};

void ChildProcessTest::givesInputFolderAndEnvironment_data()
{
    bothWays();
}

void ChildProcessTest::givesInputFolderAndEnvironment()
{
    QFETCH(bool, blocking);
    const QTemporaryDir folder;
    ChildCommand command = child({QStringLiteral("echo")});
    command.folder = folder.path();
    command.environment = QProcessEnvironment::systemEnvironment();
    command.environment->insert(QStringLiteral("CHILD_TEST"), QStringLiteral("yes"));
    command.input = QByteArray(300000, 'x') + "end";
    const ChildResult result = run(command, blocking);
    QCOMPARE(result.end, End::Exited);
    QCOMPARE(result.exitCode, 3);
    QVERIFY(!result.succeeded());
    QCOMPARE(result.output.size(), command.input.size());
    QVERIFY(result.output == command.input);
    const QList<QByteArray> said = result.errorOutput.split('|');
    QCOMPARE(said.size(), 2);
    QCOMPARE(QDir(QString::fromLocal8Bit(said[0])).canonicalPath(),
             QDir(folder.path()).canonicalPath());
    QCOMPARE(said[1], QByteArray("yes"));
}

void ChildProcessTest::keepsItsInputOpen_data()
{
    bothWays();
}

void ChildProcessTest::keepsItsInputOpen()
{
    QFETCH(bool, blocking);
    ChildCommand command = child({QStringLiteral("answer")});
    command.input = "question\n";
    command.inputUntil = "answer";
    const ChildResult result = run(command, blocking);
    QVERIFY(result.succeeded()); // it ends only when its input does
    QVERIFY(result.output.contains("thinking"));
    QVERIFY(result.output.contains("answer"));
    // What never comes does not hold it up for ever.
    command.inputUntil = "something else";
    command.limit = 500ms;
    QCOMPARE(run(command, blocking).end, End::TimedOut);
}

void ChildProcessTest::keepsALimitedOutput_data()
{
    bothWays();
}

void ChildProcessTest::keepsALimitedOutput()
{
    QFETCH(bool, blocking);
    ChildCommand command = child({QStringLiteral("much")});
    command.outputLimit = 1000;
    const ChildResult result = run(command, blocking);
    QVERIFY(result.succeeded());
    QCOMPARE(result.output.size(), 1000);
    QVERIFY(result.output.startsWith("0123"));
}

void ChildProcessTest::saysWhenItDidNotStart_data()
{
    bothWays();
}

void ChildProcessTest::saysWhenItDidNotStart()
{
    QFETCH(bool, blocking);
#ifdef HIGHRAVEN_THREAD_SANITIZER
    QSKIP("Qt waits here for a signal that the thread sanitizer holds back (docs/platforms.md)");
#endif
    const QTemporaryDir folder;
    ChildCommand command;
    command.program = folder.filePath(QStringLiteral("missing"));
    command.input = "x";
    QCOMPARE(run(command, blocking).end, End::NotStarted);
}

void ChildProcessTest::endsTheWholeTreeAtTheLimit_data()
{
    bothWays();
}

void ChildProcessTest::endsTheWholeTreeAtTheLimit()
{
    QFETCH(bool, blocking);
    const QTemporaryDir folder;
    const QString beat = folder.filePath(QStringLiteral("beat"));
    ChildCommand command = child({QStringLiteral("tree"), beat});
    // Time for the child to start its own: on a busy machine a start can take seconds.
    command.limit = testing::scaled(10s);
    QElapsedTimer time;
    time.start();
    QCOMPARE(run(command, blocking).end, End::TimedOut);
    QVERIFY(time.durationElapsed() >= command.limit - 100ms);
    QVERIFY(QFile::exists(beat)); // its own child was running
    QVERIFY(stopsGrowing(beat));
}

void ChildProcessTest::leavesNothingBehind_data()
{
    bothWays();
}

void ChildProcessTest::leavesNothingBehind()
{
    QFETCH(bool, blocking);
    const QTemporaryDir folder;
    const QString beat = folder.filePath(QStringLiteral("beat"));
    QVERIFY(run(child({QStringLiteral("leave"), beat}), blocking).succeeded());
    QVERIFY(stopsGrowing(beat));
}

// Later, the number of its group may be another program's.
void ChildProcessTest::endsTheRestAsSoonAsTheChildHasEnded()
{
#ifdef Q_OS_WIN
    QSKIP("a job has no number that another could get");
#endif
    const QTemporaryDir folder;
    const QString beat = folder.filePath(QStringLiteral("beat"));
    const ChildCommand command = child({QStringLiteral("leave"), beat});
    QProcess process;
    const ProcessTree tree(process);
    process.start(command.program, command.arguments);
    QVERIFY(process.waitForFinished(30000));
    QVERIFY(stopsGrowing(beat)); // and the tree is still there
}

void ChildProcessTest::cancels()
{
    const QTemporaryDir folder;
    const QString beat = folder.filePath(QStringLiteral("beat"));
    ChildProcess process;
    QSignalSpy finished(&process, &ChildProcess::finished);
    process.start(child({QStringLiteral("tree"), beat}));
    QTRY_VERIFY(QFile::exists(beat));
    process.cancel();
    QVERIFY(finished.isEmpty()); // never from inside the call
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
    QCOMPARE(finished[0][0].value<ChildResult>().end, End::Canceled);
    QVERIFY(!process.isRunning());
    QVERIFY(stopsGrowing(beat));
    process.cancel(); // nothing to end
    QCOMPARE(finished.size(), 1);
}

void ChildProcessTest::cancelsBeforeItsStartIsSeen_data()
{
    QTest::addColumn<bool>("running");
    QTest::newRow("at once") << false;
    QTest::newRow("with a child of its own") << true;
}

// QProcess says that it started only when the event loop runs, which can be long after.
void ChildProcessTest::cancelsBeforeItsStartIsSeen()
{
    QFETCH(bool, running);
    const QTemporaryDir folder;
    const QString beat = folder.filePath(QStringLiteral("beat"));
    ChildProcess process;
    QSignalSpy finished(&process, &ChildProcess::finished);
    process.start(child({QStringLiteral("tree"), beat}));
    for (int i = 0; running && i < 3000 && !QFile::exists(beat); ++i)
        QThread::msleep(10); // no event is handled
    QCOMPARE(QFile::exists(beat), running);
    process.cancel();
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
    QCOMPARE(finished[0][0].value<ChildResult>().end, End::Canceled);
    QVERIFY(stopsGrowing(beat));
}

void ChildProcessTest::endsWithItsOwner()
{
    const QTemporaryDir folder;
    const QString beat = folder.filePath(QStringLiteral("beat"));
    {
        ChildProcess process;
        process.start(child({QStringLiteral("tree"), beat}));
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(beat), 30000);
    }
    QVERIFY(stopsGrowing(beat));
}

void ChildProcessTest::runsAgain()
{
    // With it the child, this same program, would start a thread, and could lose its output as it
    // exits (support/TestLimits.cpp).
    QVERIFY(!qEnvironmentVariableIsSet("HIGHRAVEN_TEST_LIMIT"));
    ChildProcess process;
    QSignalSpy finished(&process, &ChildProcess::finished);
    for (int i = 1; i <= 3; ++i) {
        ChildCommand command = child({QStringLiteral("echo")});
        command.input = QByteArray::number(i);
        process.start(command);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), i, 30000);
        const auto result = finished.last()[0].value<ChildResult>();
        // How it ended first: a child that never ran, or crashed, has no output either.
        const QByteArray how = describe(result);
        QVERIFY2(result.end == End::Exited && result.exitCode == 3, how.constData());
        QVERIFY2(result.output == command.input, how.constData());
    }
}

int main(int argc, char *argv[])
{
    if (argc > 1 && std::strcmp(argv[1], "--child") == 0)
        runAsChild(argc, argv);
    QCoreApplication application(argc, argv);
    testing::guardPrograms();
    ChildProcessTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_childprocess.moc"
