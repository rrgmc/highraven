// The finished programs, each in a process of its own.
#include "platform/channel/ProgramChannel.h"
#include "platform/channel/SessionLink.h"
#include "platform/channel/StopProgram.h"
#include "platform/channel/UiChannel.h"
#include "platform/core/AppPaths.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/PrivateFiles.h"
#include "support/Program.h"
#include "support/TestFolder.h"
#include "support/Wait.h"

#include <highraven/Version.h>

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QTemporaryDir>

using namespace highraven;

namespace
{

const QString kUi = QStringLiteral("highraven");
// The two parts of one program.
const QString kWatcher = QStringLiteral("highraven-collector watching");
const QString kWatcherTray = QStringLiteral("highraven-collector-tray");
const QString kCollector = QStringLiteral("highraven-collector storing");
const QString kHook = QStringLiteral("highraven-hook");

QString fileOf(const QString &program)
{
    return program.section(u' ', 0, 0);
}

bool isTray(const QString &program)
{
    return program.endsWith(QLatin1String("-tray"));
}

// The arguments that make a resident program run with its files in `folder`.
QStringList toRun(const QString &program, const QString &folder)
{
    QStringList arguments{QStringLiteral("--data"), folder};
    if (program != kUi && !isTray(program))
        arguments << QStringLiteral("run") << program.section(u' ', 1);
    return arguments;
}

// Until the program is up. The UI says so on its channel, the others on their output. False when it
// ends, or takes too long.
bool waitUntilRunning(Program &program, const QString &name, const QString &folder)
{
    if (name != kUi)
        return program.waitForOutput("running for");
    if (program.process().state() == QProcess::Starting && !program.process().waitForStarted())
        return false;
    const QDeadlineTimer deadline(30000); // a sanitizer makes the start slow
    while (!deadline.hasExpired()) {
        if (uichannel::send(AppPaths(folder), uichannel::request(uichannel::ping), 200) ==
            uichannel::Answer::Done)
            return true;
        if (program.process().waitForFinished(0) ||
            program.process().state() == QProcess::NotRunning)
            return false;
    }
    return false;
}

QStringList contents(const QString &folder)
{
    return QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::System |
                                  QDir::NoDotAndDotDot);
}

// A second one for the same folder ends at once and says why on stderr alone. Its exit code is 0,
// or launchd would start it again and again.
bool isRefused(const QString &name, const QString &folder)
{
    Program second(fileOf(name), toRun(name, folder));
    const bool hasEnded = second.run();
    const QByteArray output = second.output();
    const QByteArray error = second.errorOutput();
    if (hasEnded && second.process().exitCode() == 0 && output.isEmpty() &&
        error.contains("already running"))
        return true;
    qWarning("exit code %d, \"%s\", \"%s\"", second.process().exitCode(), output.constData(),
             error.constData());
    return false;
}

} // namespace

class ProgramsTest : public QObject
{
    Q_OBJECT

private slots:
    void version_data();
    void version();
    void wrongArguments_data();
    void wrongArguments();
    void hookSaysNothing_data();
    void hookSaysNothing();
    void oneUi();
    void opensASessionsAddress();
    void oneWatcher();
    void hooksStartTheLogonEntry();
    void testCopiesDoNotStartAtLogon();
    void theAppStartsTheCollector();
    void runsTheWantedParts_data();
    void runsTheWantedParts();
    void keepsItsFilesInOneFolder();
    void collectorTellsItsStatus();
    void serviceCommands_data();
    void serviceCommands();
};

void ProgramsTest::version_data()
{
    QTest::addColumn<QString>("name");
    for (const QString &name : {kUi, kWatcherTray, fileOf(kCollector), kHook})
        QTest::newRow(qPrintable(name)) << name;
}

void ProgramsTest::version()
{
    QFETCH(QString, name);
    Program program(fileOf(name), {QStringLiteral("--version")});
    // Also on a server with no display.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const char *variable : {"QT_QPA_PLATFORM", "QT_PLUGIN_PATH", "DISPLAY", "WAYLAND_DISPLAY"})
        environment.remove(QLatin1String(variable));
    program.process().setProcessEnvironment(environment);

    QVERIFY2(program.run(), qPrintable(program.process().errorString()));
    QCOMPARE(program.process().exitCode(), 0);
    QCOMPARE(program.output().trimmed(), name.toLatin1() + ' ' + kVersion);
    QCOMPARE(program.errorOutput(), QByteArray());
}

void ProgramsTest::wrongArguments_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QStringList>("arguments");
    for (const QString &name : {kUi, kWatcherTray, fileOf(kCollector)}) {
        QTest::addRow("%s, unknown", qPrintable(name)) << name << QStringList{"--unknown"};
        QTest::addRow("%s, no folder", qPrintable(name)) << name << QStringList{"--data"};
    }
    const QString collector = fileOf(kCollector);
    QTest::newRow("no command") << collector << QStringList{};
    QTest::newRow("no such part") << collector << QStringList{"run", "dancing"};
    QTest::newRow("pair, the other way") << collector << QStringList{"pair", "home.example"};
}

void ProgramsTest::wrongArguments()
{
    QFETCH(QString, name);
    QFETCH(QStringList, arguments);
    const QTemporaryDir home;
    Program program(fileOf(name), arguments, home.path());
    QVERIFY(program.run());
    QCOMPARE(program.process().exitCode(), 2);
    QCOMPARE(program.output(), QByteArray());
    QVERIFY(program.errorOutput().contains("usage: " + name.toLatin1() + ' '));
    QCOMPARE(contents(home.path()), QStringList());
}

void ProgramsTest::hookSaysNothing_data()
{
    QTest::addColumn<QStringList>("arguments");
    QTest::newRow("none") << QStringList{};
    QTest::newRow("an agent") << QStringList{"--agent", "claude"};
    QTest::newRow("unknown") << QStringList{"--from-the-future", "value"};
    QTest::newRow("no folder") << QStringList{"--data"};
    // The hook would spool in one that can be, and start the real Watcher for it.
    QTest::newRow("a folder below a file")
        << QStringList{"--data", QCoreApplication::applicationFilePath() + "/data"};
#ifdef _WIN32
    QTest::newRow("a folder that cannot be") << QStringList{"--data", "\\\\?\\<>|/\t"};
#endif
}

// What the hook writes to stdout lands in the agent's context, and an exit code of 2 blocks it.
void ProgramsTest::hookSaysNothing()
{
    QFETCH(QStringList, arguments);
    const QTemporaryDir home;
    // Watcher was stopped on purpose, or the hook would start the real one, which would stay.
    const AppPaths paths(home.filePath(QStringLiteral(".highraven")));
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Watcher)));
    QFile endpoint(paths.watcherEndpointFile());
    QVERIFY(endpoint.open(QIODevice::WriteOnly));
    endpoint.write("{\"port\":0,\"token\":\"\",\"stopped\":true}");
    endpoint.close();

    Program hook(kHook, arguments, home.path());
    QVERIFY(hook.run("{\"hook_event_name\":\"Stop\"}"));
    QCOMPARE(hook.process().exitCode(), 0);
    QCOMPARE(hook.output(), QByteArray());
}

// A second start hands over to the first one.
void ProgramsTest::oneUi()
{
    const QTemporaryDir folder;
    const QTemporaryDir other;
    Program first(kUi, toRun(kUi, folder.path()));
    first.start();
    // Not waiting for it to be up: two quick clicks come to the same.
    Program second(kUi, toRun(kUi, folder.path()));
    second.start();
    Program *runs = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((runs = first.process().state() == QProcess::NotRunning    ? &second
                                     : second.process().state() == QProcess::NotRunning ? &first
                                                                                        : nullptr),
                             60000);
    Program &ended = runs == &first ? second : first;
    QCOMPARE(ended.process().exitStatus(), QProcess::NormalExit);
    QCOMPARE(ended.process().exitCode(), 0);
    QVERIFY(waitUntilRunning(*runs, kUi, folder.path()));

    Program elsewhere(kUi, toRun(kUi, other.path()));
    elsewhere.start();
    QVERIFY(waitUntilRunning(elsewhere, kUi, other.path()));
    QCOMPARE(contents(other.path()), QStringList{QStringLiteral("ui")});

    // What a crash leaves behind is in nobody's way.
    QVERIFY(runs->kill());
    Program next(kUi, toRun(kUi, folder.path()));
    next.start();
    QVERIFY(waitUntilRunning(next, kUi, folder.path()));

    // As a setup stops it before it replaces the programs.
    for (int time = 0; time < 2; ++time) { // the second time there is none
        Program quit(kUi, {QStringLiteral("--data"), folder.path(), QStringLiteral("quit")});
        QVERIFY(quit.run());
        QVERIFY2(quit.process().exitCode() == 0, quit.errorOutput().constData());
        QVERIFY(next.process().state() == QProcess::NotRunning || next.process().waitForFinished());
        QCOMPARE(next.process().exitStatus(), QProcess::NormalExit);
        QCOMPARE(next.process().exitCode(), 0);
    }
}

// As Windows starts it when a notification is clicked.
void ProgramsTest::opensASessionsAddress()
{
    const QTemporaryDir folder;
    const QStringList arguments{"--data", folder.path(), sessionLink(QStringLiteral("claude:0f"))};
    Program first(kUi, arguments);
    first.start();
    QVERIFY2(waitUntilRunning(first, kUi, folder.path()), first.errorOutput().constData());
    Program second(kUi, arguments);
    QVERIFY(second.run());
    QCOMPARE(second.process().exitCode(), 0);
    QCOMPARE(first.process().state(), QProcess::Running);
    // Of a notification that is about no session.
    Program show(kUi, {"--data", folder.path(), sessionLink({})});
    QVERIFY(show.run());
    QCOMPARE(show.process().exitCode(), 0);
    // Whatever else a web page asks for.
    Program other(kUi, {"--data", folder.path(), "highraven:delete/claude%3A0f"});
    QVERIFY(other.run());
    QCOMPARE(other.process().exitCode(), 2);
}

// Headless or with the icon, one runs for a folder. The one with the icon takes over from a
// headless one: at sign-in the hooks can be faster than the logon entries.
void ProgramsTest::oneWatcher()
{
    const TestFolder folder;
    Program headless(fileOf(kWatcher), toRun(kWatcher, folder.path()));
    headless.start();
    QVERIFY2(headless.waitForOutput("running for"), headless.errorOutput().constData());
    QVERIFY(isRefused(kWatcher, folder.path()));

    Program tray(fileOf(kWatcherTray), toRun(kWatcherTray, folder.path()));
    tray.start();
    QVERIFY2(tray.waitForOutput("running for"), tray.errorOutput().constData());
    QVERIFY(headless.process().state() == QProcess::NotRunning ||
            headless.process().waitForFinished());
    QCOMPARE(headless.process().exitStatus(), QProcess::NormalExit);
    QCOMPARE(headless.process().exitCode(), 0);
    const auto status = askProgram(AppPaths(folder.path()), App::Watcher, {{"do", "status"}},
                                   std::chrono::seconds(30));
    QVERIFY(status);
    QCOMPARE(status->value(QLatin1String("pid")).toInteger(), tray.process().processId());
    QCOMPARE(status->value(QLatin1String("tray")), QJsonValue(true));
    QVERIFY(isRefused(kWatcher, folder.path()));
    QVERIFY(isRefused(kWatcherTray, folder.path()));

#ifndef Q_OS_WIN // where a program with windows has no console to be asked through
    QVERIFY(tray.stop());
    QCOMPARE(tray.process().exitStatus(), QProcess::NormalExit);
    QCOMPARE(tray.process().exitCode(), 0);
#endif
}

// With a logon entry, hooks bring up the program with the icon.
void ProgramsTest::hooksStartTheLogonEntry()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Watcher)));
    QFile start(paths.watcherStartFile());
    QVERIFY(start.open(QIODevice::WriteOnly));
    start.write(QJsonDocument(QJsonObject{{"program", Program(kWatcherTray).process().program()}})
                    .toJson());
    start.close();

    Program hook(kHook, {"--data", folder.path(), "--agent", "claude"});
    QVERIFY(hook.run("{\"hook_event_name\":\"Stop\",\"session_id\":\"a\"}"));
    QCOMPARE(hook.output(), QByteArray());
    std::optional<QJsonObject> status;
    QTRY_VERIFY_WITH_TIMEOUT(
        (status = askProgram(paths, App::Watcher, {{"do", "status"}}, std::chrono::seconds(1))),
        60000);
    const qint64 pid = status->value(QLatin1String("pid")).toInteger();
    const bool isTheTray = status->value(QLatin1String("tray")).toBool();
    // It is nobody's child, so it has to be ended here.
    askProgram(paths, App::Watcher, {{"do", "stop"}}, std::chrono::seconds(30));
    InstanceLock lock(paths, App::Watcher);
    const QDeadlineTimer deadline(30000);
    while (lock.take() != InstanceLock::Result::Taken) {
        if (deadline.hasExpired()) {
            killProcess(pid);
            QFAIL("it did not stop");
        }
        QTest::qWait(20);
    }
    QVERIFY(isTheTray);
}

void ProgramsTest::testCopiesDoNotStartAtLogon()
{
    const QTemporaryDir folder;
    const QString name = fileOf(kCollector);
    for (const char *wish : {"on", "off"}) {
        Program program(fileOf(name), {"--data", folder.path(), "autostart", wish});
        QVERIFY(program.run());
        QCOMPARE(program.process().exitCode(), 1);
        QVERIFY2(program.errorOutput().contains("test copy"), program.errorOutput());
    }
    Program wrong(name, {"--data", folder.path(), "autostart", "perhaps"});
    QVERIFY(wrong.run());
    QCOMPARE(wrong.process().exitCode(), 2);
}

// docs/one-app.md, "The app and the collector": the app starts this computer's collector for its
// role, and stopping the app stops both.
void ProgramsTest::theAppStartsTheCollector()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Collector)));
    QFile config(paths.configFile(App::Collector));
    QVERIFY(config.open(QIODevice::WriteOnly));
    config.write(R"({"role": "primary", "listen": "localhost", "port": 0})");
    config.close();

    Program app(fileOf(kWatcherTray), toRun(kWatcherTray, folder.path()));
    app.start();
    QVERIFY2(waitUntilRunning(app, kWatcherTray, folder.path()), app.errorOutput().constData());
    // Until it answers: one that is still starting may take longer than the end of the app waits
    // for it (CollectorStarter's own tests stop one of those).
    QTRY_VERIFY_WITH_TIMEOUT(
        askProgram(paths, App::Collector, {{"do", "status"}}, std::chrono::seconds(1))
            .value_or(QJsonObject())
            .value("ok")
            .toBool(),
        60000);

    Program stop(fileOf(kWatcher),
                 {QStringLiteral("--data"), folder.path(), QStringLiteral("stop")});
    QVERIFY(stop.run());
    QVERIFY2(stop.process().exitCode() == 0, stop.errorOutput().constData());
    QVERIFY(app.process().state() == QProcess::NotRunning || app.process().waitForFinished());
    QCOMPARE(app.process().exitCode(), 0);
    QVERIFY(!isProgramRunning(paths, App::Collector));
    // It was asked to stop, and closed its database.
    QVERIFY(!QFile::exists(
        QDir(paths.dataFolder(App::Collector)).filePath(QStringLiteral("collector.db-wal"))));
}

// Without a part named, `run` begins those that this computer needs (docs/one-app.md, "The two
// parts"), and stops them together.
void ProgramsTest::runsTheWantedParts_data()
{
    QTest::addColumn<QByteArray>("role");
    QTest::addColumn<bool>("hasAgents");
    QTest::addColumn<bool>("watches");
    QTest::addColumn<bool>("stores");
    QTest::newRow("a server") << QByteArray("primary") << false << false << true;
    QTest::newRow("a laptop") << QByteArray("off") << true << true << false;
    QTest::newRow("both") << QByteArray("primary") << true << true << true;
}

void ProgramsTest::runsTheWantedParts()
{
    QFETCH(QByteArray, role);
    QFETCH(bool, hasAgents);
    QFETCH(bool, watches);
    QFETCH(bool, stores);
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const auto write = [&paths](App app, const QByteArray &text) {
        QFile file(paths.configFile(app));
        return ensurePrivateFolder(paths.dataFolder(app)) && file.open(QIODevice::WriteOnly) &&
               file.write(text) > 0;
    };
    const QByteArray config =
        "{\"listen\": \"localhost\", \"port\": 0, \"role\": \"" + role + "\"}";
    QVERIFY(write(App::Collector, config));
    if (hasAgents)
        QVERIFY(write(App::Watcher, "{}"));
    const QString name = fileOf(kCollector);
    Program both(name, {QStringLiteral("--data"), folder.path(), QStringLiteral("run")});
    both.start();
    QVERIFY2(both.waitForOutput("running for"), both.errorOutput().constData());
    const auto answers = [&paths](App app) {
        return askProgram(paths, app, {{"do", "status"}}, std::chrono::seconds(1)).has_value();
    };
    QTRY_VERIFY_WITH_TIMEOUT(answers(App::Collector) == stores, 60000);
    QCOMPARE(answers(App::Watcher), watches);

    for (int time = 0; time < 2; ++time) { // the second time there is none
        Program stop(name, {QStringLiteral("--data"), folder.path(), QStringLiteral("stop")});
        QVERIFY(stop.run());
        QVERIFY2(stop.process().exitCode() == 0, stop.errorOutput().constData());
        QVERIFY(both.process().state() == QProcess::NotRunning || both.process().waitForFinished());
        QCOMPARE(both.process().exitStatus(), QProcess::NormalExit);
        QCOMPARE(both.process().exitCode(), 0);
    }
    QVERIFY(!isProgramRunning(paths, App::Collector));
    QVERIFY(!isProgramRunning(paths, App::Watcher));
}

void ProgramsTest::keepsItsFilesInOneFolder()
{
    const QTemporaryDir home;
    const QTemporaryDir folder;
    Program test(fileOf(kWatcher), toRun(kWatcher, folder.path()), home.path());
    test.start();
    QVERIFY2(test.waitForOutput("running for"), test.errorOutput().constData());
    QCOMPARE(contents(home.path()), QStringList());
    QCOMPARE(contents(folder.path()), QStringList{QStringLiteral("watcher")});

    // The installed copy runs beside it, in the home folder.
    Program installed(fileOf(kWatcher), {QStringLiteral("run"), QStringLiteral("watching")},
                      home.path());
    installed.start();
    QVERIFY2(installed.waitForOutput("running for"), installed.errorOutput().constData());
    QCOMPARE(contents(home.path()), QStringList{QStringLiteral(".highraven")});

    // Asked as a service manager does it.
    QVERIFY(test.stop());
    QCOMPARE(test.process().exitStatus(), QProcess::NormalExit);
    QCOMPARE(test.process().exitCode(), 0);
}

void ProgramsTest::collectorTellsItsStatus()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const QStringList status{QStringLiteral("--data"), folder.path(), QStringLiteral("status")};

    Program before(fileOf(kCollector), status);
    QVERIFY(before.run());
    QCOMPARE(before.process().exitCode(), 1);
    QVERIFY2(before.output().startsWith("not running"), before.output());
    QVERIFY2(before.output().contains("pairing.json"), before.output()); // why

    Program collector(fileOf(kCollector), toRun(kCollector, folder.path()));
    collector.start();
    QVERIFY2(collector.waitForOutput("running for"), collector.errorOutput().constData());
    Program during(fileOf(kCollector), status);
    QVERIFY(during.run());
    QCOMPARE(during.process().exitCode(), 0);
    const QByteArray said = during.output();
    QVERIFY2(said.startsWith("running: \"") && said.contains("version " + QByteArray(kVersion)),
             said);
    QVERIFY2(said.contains("0 sessions"), said);
    QVERIFY(isRefused(kCollector, folder.path())); // one runs for a folder

    QVERIFY(collector.stop());
    QCOMPARE(collector.process().exitCode(), 0);
    const QStringList files = contents(paths.dataFolder(App::Collector));
    QVERIFY(files.contains(QStringLiteral("collector.db")));
    QVERIFY2(!files.contains(QStringLiteral("collector.db-wal")), qPrintable(files.join(u' ')));
}

void ProgramsTest::serviceCommands_data()
{
    QTest::addColumn<QStringList>("command");
    QTest::addColumn<int>("exitCode");
    QTest::addColumn<QByteArray>("says");
#ifdef _WIN32
    // The tests may change nothing of the system, whoever runs them.
    QTest::newRow("install") << QStringList{"install"} << 1 << QByteArray("HIGHRAVEN_NO_SYSTEM");
    QTest::newRow("move") << QStringList{"install", "--move-data"} << 1
                          << QByteArray("HIGHRAVEN_NO_SYSTEM");
    QTest::newRow("uninstall") << QStringList{"uninstall"} << 1
                               << QByteArray("HIGHRAVEN_NO_SYSTEM");
    QTest::newRow("start") << QStringList{"start"} << 1 << QByteArray("HIGHRAVEN_NO_SYSTEM");
    QTest::newRow("status") << QStringList{"status"} << 1
                            << QByteArray("there is no service HighRavenCollector-");
    QTest::newRow("run by hand") << QStringList{"run"} << 1 << QByteArray("only Windows");
    QTest::newRow("nothing") << QStringList{} << 2 << QByteArray("usage: ");
    QTest::newRow("unknown") << QStringList{"restart"} << 2 << QByteArray("usage: ");
    QTest::newRow("too much") << QStringList{"install", "--data", "x"} << 2
                              << QByteArray("usage: ");
#else
    QTest::newRow("install") << QStringList{"install"} << 1 << QByteArray("for Windows");
#endif
}

void ProgramsTest::serviceCommands()
{
    QFETCH(QStringList, command);
    QFETCH(int, exitCode);
    QFETCH(QByteArray, says);
    const QTemporaryDir folder;
    Program program(
        fileOf(kCollector),
        QStringList{QStringLiteral("--data"), folder.path(), QStringLiteral("service")} + command);
    QVERIFY(program.run());
    const QByteArray said = program.output() + program.errorOutput();
    QVERIFY2(program.process().exitCode() == exitCode, said);
    QVERIFY2(said.contains(says), said);
    QCOMPARE(contents(folder.path()), QStringList());
}

QTEST_GUILESS_MAIN(ProgramsTest)
#include "tst_programs.moc"
