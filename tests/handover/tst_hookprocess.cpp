// The finished hook, one process at a time.
#include "handover/HookCopy.h"
#include "platform/core/ChildProcess.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/PrivateFiles.h"
#include "support/Wait.h"
#include "watcher/Endpoint.h"
#include "watcher/HandOver.h"
#include "watcher/TrackingPause.h"

#include <QElapsedTimer>
#include <QFile>
#include <QHostAddress>
#include <QProcessEnvironment>
#include <QTcpServer>
#include <QTcpSocket>

#include <optional>

using namespace highraven;
using namespace std::chrono_literals;

namespace
{

ChildCommand command(const HookCopy &copy, const QStringList &more = {},
                     const QByteArray &input = hookInput(1))
{
    ChildCommand command;
    command.program = copy.hook();
    command.arguments = copy.arguments(more);
    command.input = input;
    command.limit = 60s;
    return command;
}

void set(ChildCommand &command, const char *name, const char *value)
{
    if (!command.environment)
        command.environment = QProcessEnvironment::systemEnvironment();
    command.environment->insert(QString::fromLatin1(name), QString::fromLatin1(value));
}

QByteArray content(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool wroteEndpoint(const HookCopy &copy, quint16 port, bool stopped = false)
{
    QString error;
    Endpoint endpoint(copy.paths());
    return ensurePrivateFolder(copy.paths().dataFolder(App::Watcher), &error) &&
           (stopped ? endpoint.withdraw(true, &error) : endpoint.announce(port, &error));
}

// The one event of the spool.
std::optional<HandOver> spooled(const HookCopy &copy)
{
    const QStringList files = copy.spoolFiles();
    return files.size() == 1
               ? HandOver::fromJson(content(copy.paths().spoolFolder() + u'/' + files.first()))
               : std::nullopt;
}

// Whether a hook tried to start Watcher.
bool triedToStart(const HookCopy &copy)
{
    return QFile::exists(copy.paths().spoolFolder() + QStringLiteral("/started"));
}

} // namespace

class HookProcessTest : public QObject
{
    Q_OBJECT

private slots:
    void handsOver();
    void spoolsWithNoWatcher();
    void leavesAStoppedWatcherAlone();
    void spoolsWhatIsRefused();
    void givesUpAfter200Ms();
    void sendsNothingToAStranger();
    void spoolsAnEndingFirst();
    void takesItBackWhenItArrived();
    void aStatusLineIsNeverKept();
    void whatIsLiveOnlyIsNeverKept();
    void doesNothingWhilePaused();
    void aDamagedSettingPausesNothing();
    void skipsOurOwnSummaries();
    void refusesWhatIsNoEvent_data();
    void refusesWhatIsNoEvent();
    void outlastsATermination();
    void startsWatcher();
    void startsItOnceAMinute();
};

void HookProcessTest::handsOver()
{
    const HookCopy copy;
    InstanceLock lock(copy.paths(), App::Watcher);
    QCOMPARE(lock.take(), InstanceLock::Result::Taken);
    RecordingSink sink;
    // Watcher reads the spool again only when another event arrives, so a copy that the hook
    // spooled would stay there.
    Intake intake(copy.paths(), sink, {.spoolInterval = 1h});
    sink.intake = &intake;
    QString error;
    QVERIFY(intake.start(&error));
    const QDateTime before = QDateTime::currentDateTimeUtc();
    // On a busy machine Watcher's thread can wait more than 200 ms for a processor, and the hook
    // then spools the event as it must (givesUpAfter200Ms()). Here the hand-over itself is under
    // test, so it has time.
    ChildCommand hook = command(copy, {QStringLiteral("--hand-over-ms"), QStringLiteral("10000")},
                                hookInput(1, 200000));
    set(hook, "CLAUDE_CONFIG_DIR", "somewhere");
    const ChildResult result = runChild(hook);
    QVERIFY(result.succeeded());
    QCOMPARE(result.output, QByteArray());
    QCOMPARE(result.errorOutput, QByteArray());
    QTRY_COMPARE(sink.events.size(), 1);
    const HandOver event = sink.events.first();
    QCOMPARE(event.agent, QStringLiteral("claude"));
    QCOMPARE(event.configDir, QStringLiteral("somewhere"));
    QCOMPARE(event.input[QStringLiteral("padding")].toString().size(), 200000);
    QVERIFY(!event.spooled);
    QVERIFY(before.msecsTo(event.at) >= -50);
    QVERIFY(event.at <= event.arrived);
    // A hook that had no 202 would have tried to start Watcher, and complained above that it could
    // not.
    QVERIFY(!triedToStart(copy));
    // Watcher keeps a copy in the spool while the event is not handled, which here is until the
    // hook's process has ended. On a busy machine its thread can take seconds to remove it.
    QVERIFY2(highraven::testing::waitUntil([&copy] { return copy.spoolFiles().isEmpty(); }, 60s),
             qPrintable(copy.spoolFiles().join(QStringLiteral(", "))));
}

void HookProcessTest::spoolsWithNoWatcher()
{
    const HookCopy copy;
    const ChildResult result = runChild(command(copy));
    QVERIFY(result.succeeded());
    QCOMPARE(result.output, QByteArray());
    const auto event = spooled(copy);
    QVERIFY(event);
    QCOMPARE(event->input[QStringLiteral("number")].toInt(), 1);
    QVERIFY(triedToStart(copy));
    // Nobody else on this computer can read any of it.
    const QString file = copy.paths().spoolFolder() + u'/' + copy.spoolFiles().first();
    for (const QString &path : {copy.paths().root(), copy.paths().spoolFolder(), file})
        QVERIFY2(isPrivate(path), qPrintable(path));
}

void HookProcessTest::leavesAStoppedWatcherAlone()
{
    const HookCopy copy;
    QVERIFY(wroteEndpoint(copy, 0, true));
    QVERIFY(runChild(command(copy)).succeeded());
    QVERIFY(spooled(copy));
    QVERIFY(!triedToStart(copy));
}

void HookProcessTest::spoolsWhatIsRefused()
{
    const HookCopy copy;
    InstanceLock lock(copy.paths(), App::Watcher);
    QCOMPARE(lock.take(), InstanceLock::Result::Taken);
    RecordingSink sink;
    Intake intake(copy.paths(), sink, {});
    QString error;
    QVERIFY(intake.start(&error));
    // Another token than the running Watcher's.
    QVERIFY(QFile::remove(copy.paths().watcherEndpointFile()));
    QVERIFY(wroteEndpoint(copy, intake.port()));
    const ChildResult result = runChild(command(copy));
    QVERIFY(result.succeeded());
    QCOMPARE(result.output, QByteArray());
    QVERIFY2(result.errorOutput.contains("401"), result.errorOutput);
    QVERIFY(spooled(copy));
    QVERIFY(!triedToStart(copy)); // it runs
    QCOMPARE(sink.events.size(), 0);
}

void HookProcessTest::givesUpAfter200Ms()
{
    const HookCopy copy;
    InstanceLock lock(copy.paths(), App::Watcher);
    QCOMPARE(lock.take(), InstanceLock::Result::Taken);
    QTcpServer silent;
    QVERIFY(silent.listen(QHostAddress::LocalHost));
    QVERIFY(wroteEndpoint(copy, silent.serverPort()));
    QElapsedTimer time;
    qint64 connected = -1;
    qint64 letGo = -1;
    connect(&silent, &QTcpServer::newConnection, &silent, [&] {
        connected = time.elapsed();
        connect(silent.nextPendingConnection(), &QTcpSocket::disconnected, &silent,
                [&] { letGo = time.elapsed(); });
    });
    ChildResult result;
    ChildProcess hook;
    connect(&hook, &ChildProcess::finished, &silent, [&](const ChildResult &end) { result = end; });
    time.start();
    hook.start(command(copy));
    QTRY_VERIFY_WITH_TIMEOUT(!hook.isRunning(), 60000);
    const qint64 elapsed = time.elapsed();
    QTRY_VERIFY(letGo >= 0);
    QVERIFY(result.succeeded());
    QVERIFY(spooled(copy));
    QVERIFY(elapsed >= 190);
    // Only the wait itself: on a busy machine the start of a process alone can take seconds.
    QVERIFY2(letGo - connected < 5000, qPrintable(QString::number(letGo - connected)));
}

// After a crash endpoint.json still names Watcher's old port, which another program can take.
void HookProcessTest::sendsNothingToAStranger()
{
    const HookCopy copy;
    QTcpServer stranger;
    QVERIFY(stranger.listen(QHostAddress::LocalHost));
    QVERIFY(wroteEndpoint(copy, stranger.serverPort()));
    QVERIFY(runChild(command(copy)).succeeded());
    QVERIFY(spooled(copy));
    QVERIFY(triedToStart(copy));
    QVERIFY(!stranger.waitForNewConnection(0));
}

// The agent ends its last hooks within a second, so their event is safe before anything else.
void HookProcessTest::spoolsAnEndingFirst()
{
    const HookCopy copy;
    InstanceLock lock(copy.paths(), App::Watcher);
    QCOMPARE(lock.take(), InstanceLock::Result::Taken);
    QTcpServer silent;
    QVERIFY(silent.listen(QHostAddress::LocalHost));
    QVERIFY(wroteEndpoint(copy, silent.serverPort()));
    QStringList atConnection;
    connect(&silent, &QTcpServer::newConnection, &silent,
            [&] { atConnection = copy.spoolFiles(); });
    ChildProcess hook;
    hook.start(command(copy, {QStringLiteral("--spool-first")}));
    QTRY_COMPARE_WITH_TIMEOUT(atConnection.size(), 1, 30000);
    QVERIFY(atConnection.first().endsWith(QStringLiteral(".json")));
    hook.cancel(); // killed while it waits
    QTRY_VERIFY(!hook.isRunning());
    QVERIFY(spooled(copy));
}

void HookProcessTest::takesItBackWhenItArrived()
{
    const HookCopy copy;
    InstanceLock lock(copy.paths(), App::Watcher);
    QCOMPARE(lock.take(), InstanceLock::Result::Taken);
    RecordingSink sink;
    Intake intake(copy.paths(), sink, {});
    sink.intake = &intake;
    QString error;
    QVERIFY(intake.start(&error));
    for (int i = 1; i <= 10; ++i)
        QVERIFY(
            runChild(command(copy, {QStringLiteral("--spool-first")}, hookInput(i))).succeeded());
    QTRY_COMPARE(sink.numbers(), (QList<int>{1, 2, 3, 4, 5, 6, 7, 8, 9, 10}));
    QTRY_COMPARE(copy.spoolFiles(), QStringList());
}

// Neither sent, with Watcher running, nor kept for later, and Watcher is not started.
// It comes over and over, and its input has the account's email.
void HookProcessTest::aStatusLineIsNeverKept()
{
    const QByteArray input =
        R"({"email":"someone@example.com","conversation_id":"c1","tool_confirmation_pending":true})";
    const QStringList options{QStringLiteral("--status-line"), QStringLiteral("--hand-over-ms"),
                              QStringLiteral("10000")};
    const HookCopy copy;
    const ChildResult alone = runChild(command(copy, options, input));
    QVERIFY(alone.succeeded());
    QCOMPARE(alone.output, QByteArray());
    QCOMPARE(copy.spoolFiles(), QStringList());
    QVERIFY(!triedToStart(copy));

    InstanceLock lock(copy.paths(), App::Watcher);
    QCOMPARE(lock.take(), InstanceLock::Result::Taken);
    RecordingSink sink;
    Intake intake(copy.paths(), sink, {.spoolInterval = 1h});
    sink.intake = &intake;
    QString error;
    QVERIFY(intake.start(&error));
    const ChildResult result = runChild(command(copy, options, input));
    QVERIFY(result.succeeded());
    QCOMPARE(result.output, QByteArray());
    QTRY_COMPARE(sink.events.size(), 1);
    const QJsonObject state = sink.events.first().input;
    QVERIFY(state[QStringLiteral("toolConfirmationPending")].toBool());
    QVERIFY(!state.contains(QStringLiteral("email")));
}

// The same for what our mod says, whose input goes on as it is.
void HookProcessTest::whatIsLiveOnlyIsNeverKept()
{
    const QByteArray input =
        R"({"hook_event_name":"HighRavenState","session_id":"s1","status":"busy"})";
    const QStringList options{QStringLiteral("--live-only"), QStringLiteral("--hand-over-ms"),
                              QStringLiteral("10000")};
    const HookCopy copy;
    const ChildResult alone = runChild(command(copy, options, input));
    QVERIFY(alone.succeeded());
    QCOMPARE(alone.output, QByteArray());
    QCOMPARE(copy.spoolFiles(), QStringList());
    QVERIFY(!triedToStart(copy));

    InstanceLock lock(copy.paths(), App::Watcher);
    QCOMPARE(lock.take(), InstanceLock::Result::Taken);
    RecordingSink sink;
    Intake intake(copy.paths(), sink, {.spoolInterval = 1h});
    sink.intake = &intake;
    QString error;
    QVERIFY(intake.start(&error));
    QVERIFY(runChild(command(copy, options, input)).succeeded());
    QTRY_COMPARE(sink.events.size(), 1);
    QCOMPARE(sink.events.first().input, QJsonDocument::fromJson(input).object());
}

void HookProcessTest::doesNothingWhilePaused()
{
    const HookCopy copy;
    QString error;
    QVERIFY2(setTrackingPaused(copy.paths(), true, &error), qPrintable(error));
    QVERIFY(isTrackingPaused(copy.paths()));
    const QStringList endingToo{QStringLiteral("--spool-first")};
    for (const QStringList &more : {QStringList(), endingToo}) {
        // An input that no pipe takes whole, so the hook has to read it.
        const ChildResult result = runChild(command(copy, more, hookInput(1, 1024 * 1024)));
        QVERIFY(result.succeeded());
        QCOMPARE(result.output, QByteArray());
        QCOMPARE(result.errorOutput, QByteArray());
    }
    QVERIFY(!QFile::exists(copy.paths().spoolFolder()));

    InstanceLock lock(copy.paths(), App::Watcher);
    QCOMPARE(lock.take(), InstanceLock::Result::Taken);
    RecordingSink sink;
    Intake intake(copy.paths(), sink, {});
    sink.intake = &intake;
    QVERIFY(intake.start(&error));
    QVERIFY(runChild(command(copy, {}, hookInput(2))).succeeded());
    QVERIFY2(setTrackingPaused(copy.paths(), false, &error), qPrintable(error));
    QVERIFY(!isTrackingPaused(copy.paths()));
    QVERIFY(runChild(command(copy, {}, hookInput(3))).succeeded());
    QTRY_COMPARE(sink.numbers(), QList<int>{3});
}

void HookProcessTest::aDamagedSettingPausesNothing()
{
    const HookCopy copy;
    QVERIFY(ensurePrivateFolder(copy.paths().dataFolder(App::Watcher)));
    QFile file(copy.paths().hookSettingsFile());
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{\"disabled\": true");
    file.close();
    const ChildResult result = runChild(command(copy));
    QVERIFY(result.succeeded());
    QVERIFY2(result.errorOutput.contains("hook.json"), result.errorOutput);
    QVERIFY(spooled(copy));
}

void HookProcessTest::skipsOurOwnSummaries()
{
    const HookCopy copy;
    ChildCommand hook = command(copy);
    set(hook, "HIGHRAVEN_SUMMARY", "1");
    QVERIFY(runChild(hook).succeeded());
    QVERIFY(!QFile::exists(copy.paths().root()));
}

void HookProcessTest::refusesWhatIsNoEvent_data()
{
    QTest::addColumn<QByteArray>("input");
    QTest::newRow("nothing") << QByteArray();
    QTest::newRow("not JSON") << QByteArray("hello");
    QTest::newRow("cut short") << hookInput(1).chopped(1);
    QTest::newRow("far too long") << hookInput(1, 17 * 1024 * 1024);
}

void HookProcessTest::refusesWhatIsNoEvent()
{
    QFETCH(QByteArray, input);
    const HookCopy copy;
    const ChildResult result = runChild(command(copy, {}, input));
    QVERIFY(result.succeeded());
    QCOMPARE(result.output, QByteArray());
    QVERIFY(result.errorOutput.startsWith("highraven-hook: "));
    QVERIFY(!QFile::exists(copy.paths().root()));
}

// SIGTERM, which `claude -p` sends its hooks as soon as it has its answer. Windows has none.
void HookProcessTest::outlastsATermination()
{
#ifdef _WIN32
    QSKIP("only on systems with signals");
#else
    const HookCopy copy;
    QProcess hook;
    hook.start(copy.hook(), copy.arguments());
    QVERIFY(hook.waitForStarted());
    // It ignores the signal before it reads. This is far more than a pipe holds, so once all of it
    // is written, the hook has begun to read. A new copy can take a while to start on macOS.
    const QByteArray input = hookInput(1, 1024 * 1024);
    hook.write(input.chopped(1));
    QTRY_COMPARE(hook.bytesToWrite(), 0);
    hook.terminate();
    hook.write(input.last(1));
    hook.closeWriteChannel();
    QVERIFY(hook.waitForFinished(30000));
    QCOMPARE(hook.exitStatus(), QProcess::NormalExit);
    QCOMPARE(hook.exitCode(), 0);
    QVERIFY(spooled(copy));
#endif
}

// The agent may end everything its hook started when the hook is done, and so does runChild().
void HookProcessTest::startsWatcher()
{
    const HookCopy copy(true);
    const QString root = copy.paths().root();
    ChildCommand hook = command(copy);
    set(hook, "CLAUDE_CODE_TEST", "1");
    set(hook, "ANTHROPIC_TEST", "1");
    set(hook, "KEPT_TEST", "1");
    const ChildResult result = runChild(hook);
    QVERIFY(result.succeeded());
    QCOMPARE(result.output, QByteArray());
    QCOMPARE(result.errorOutput, QByteArray());
    QTRY_COMPARE_WITH_TIMEOUT(content(root + QStringLiteral("/recorded")), QByteArray("1\n"),
                              60000);
    const QList<QByteArray> variables = content(root + QStringLiteral("/variables")).split('\n');
    QVERIFY(variables.contains("KEPT_TEST"));
    QVERIFY(!variables.contains("CLAUDE_CODE_TEST"));
    QVERIFY(!variables.contains("ANTHROPIC_TEST"));

    // From here on it is there.
    QVERIFY(runChild(command(copy, {}, hookInput(2))).succeeded());
    QTRY_COMPARE_WITH_TIMEOUT(content(root + QStringLiteral("/recorded")), QByteArray("1\n2\n"),
                              60000);

    QFile quit(root + QStringLiteral("/quit"));
    QVERIFY(quit.open(QIODevice::WriteOnly));
    // The QTRY macros look more than once, and each of these can only succeed once.
    InstanceLock lock(copy.paths(), App::Watcher);
    bool ended = false;
    QTRY_VERIFY_WITH_TIMEOUT(ended = ended || lock.take() == InstanceLock::Result::Taken, 60000);
#ifdef _WIN32
    // Its file can be removed once the process is gone, a moment after the lock.
    const QString program =
        QFileInfo(copy.hook()).path() + QStringLiteral("/highraven-collector.exe");
    QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(program) || QFile::remove(program), 60000);
#endif
}

void HookProcessTest::startsItOnceAMinute()
{
    const HookCopy copy; // with nothing to start, which the hook complains of
    int tried = 0;
    for (int i = 0; i < 5; ++i)
        tried += runChild(command(copy)).errorOutput.contains("cannot start") ? 1 : 0;
    QCOMPARE(tried, 1);
    QCOMPARE(copy.spoolFiles().size(), 5);
}

QTEST_GUILESS_MAIN(HookProcessTest)
#include "tst_hookprocess.moc"
