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

#include <highraven/Version.h>

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

namespace
{

const QString kUi = QStringLiteral("highraven");
const QString kReporter = QStringLiteral("highraven-reporter");
const QString kReporterTray = QStringLiteral("highraven-reporter-tray");
const QString kCollector = QStringLiteral("highraven-collector");
const QString kCollectorTray = QStringLiteral("highraven-collector-tray");
const QString kHook = QStringLiteral("highraven-hook");

bool isTray(const QString &program)
{
    return program.endsWith(QLatin1String("-tray"));
}

// The arguments that make a resident program run with its files in `folder`.
QStringList toRun(const QString &program, const QString &folder)
{
    QStringList arguments{QStringLiteral("--data"), folder};
    if (program != kUi && !isTray(program))
        arguments << QStringLiteral("run");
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
    void uiStarts();
    void oneUi();
    void opensASessionsAddress();
    void oneOfEachApp_data();
    void oneOfEachApp();
    void theTrayTakesOver_data();
    void theTrayTakesOver();
    void theCollectorStartsAgain();
    void hooksStartTheLogonEntry();
    void testCopiesDoNotStartAtLogon();
    void stopsWhenAsked_data();
    void stopsWhenAsked();
    void stopsByCommand_data();
    void stopsByCommand();
    void theAppStartsTheCollector();
    void keepsItsFilesInOneFolder();
    void collectorTellsItsStatus();
    void serviceCommands_data();
    void serviceCommands();
};

void ProgramsTest::version_data()
{
    QTest::addColumn<QString>("name");
    for (const QString &name : {kUi, kReporter, kReporterTray, kCollector, kCollectorTray, kHook})
        QTest::newRow(qPrintable(name)) << name;
}

void ProgramsTest::version()
{
    QFETCH(QString, name);
    Program program(name, {QStringLiteral("--version")});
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
    for (const QString &name : {kUi, kReporter, kReporterTray, kCollector, kCollectorTray}) {
        QTest::addRow("%s, unknown", qPrintable(name)) << name << QStringList{"--unknown"};
        QTest::addRow("%s, no folder", qPrintable(name)) << name << QStringList{"--data"};
    }
    for (const QString &name : {kReporter, kCollector})
        QTest::addRow("%s, no command", qPrintable(name)) << name << QStringList{};
}

void ProgramsTest::wrongArguments()
{
    QFETCH(QString, name);
    QFETCH(QStringList, arguments);
    const QTemporaryDir home;
    Program program(name, arguments, home.path());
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
    QTest::newRow("an agent") << QStringList{"--agent", "claude", "--account", "work"};
    QTest::newRow("unknown") << QStringList{"--from-the-future", "value"};
    QTest::newRow("no folder") << QStringList{"--data"};
    // The hook would spool in one that can be, and start the real Reporter for it.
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
    // Reporter was stopped on purpose, or the hook would start the real one, which would stay.
    const AppPaths paths(home.filePath(QStringLiteral(".highraven")));
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Reporter)));
    QFile endpoint(paths.reporterEndpointFile());
    QVERIFY(endpoint.open(QIODevice::WriteOnly));
    endpoint.write("{\"port\":0,\"token\":\"\",\"stopped\":true}");
    endpoint.close();

    Program hook(kHook, arguments, home.path());
    QVERIFY(hook.run("{\"hook_event_name\":\"Stop\"}"));
    QCOMPARE(hook.process().exitCode(), 0);
    QCOMPARE(hook.output(), QByteArray());
}

void ProgramsTest::uiStarts()
{
    const QTemporaryDir folder;
    Program ui(kUi, {QStringLiteral("--data"), folder.path()});
    ui.start();
    QVERIFY2(waitUntilRunning(ui, kUi, folder.path()), ui.errorOutput().constData());
    QCOMPARE(ui.process().state(), QProcess::Running);
    QCOMPARE(contents(folder.path()), QStringList{QStringLiteral("ui")});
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

    // What a crash leaves behind is in nobody's way.
    QVERIFY(runs->kill());
    Program next(kUi, toRun(kUi, folder.path()));
    next.start();
    QVERIFY(waitUntilRunning(next, kUi, folder.path()));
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

void ProgramsTest::oneOfEachApp_data()
{
    QTest::addColumn<QString>("first");
    QTest::addColumn<QString>("second");
    for (const auto &[headless, tray] :
         {std::pair{kReporter, kReporterTray}, std::pair{kCollector, kCollectorTray}}) {
        QTest::addRow("%s, then headless", qPrintable(tray)) << tray << headless;
        QTest::addRow("%s twice", qPrintable(headless)) << headless << headless;
        QTest::addRow("%s twice", qPrintable(tray)) << tray << tray;
    }
}

void ProgramsTest::oneOfEachApp()
{
    QFETCH(QString, first);
    QFETCH(QString, second);
    const TestFolder folder;
    const TestFolder other;

    Program holder(first, toRun(first, folder.path()));
    holder.start();
    QVERIFY2(holder.waitForOutput("running for"), holder.errorOutput().constData());

    {
        Program refused(second, toRun(second, folder.path()));
        QVERIFY(refused.run());
        QCOMPARE(refused.process().exitCode(), 0); // or launchd starts it again and again
        QVERIFY2(refused.errorOutput().contains("already running"), refused.errorOutput());
        QCOMPARE(refused.output(), QByteArray());

        Program elsewhere(second, toRun(second, other.path()));
        elsewhere.start();
        QVERIFY2(elsewhere.waitForOutput("running for"), elsewhere.errorOutput().constData());
    }

    // The lock goes with the process, however it ends.
    QVERIFY(holder.kill());
    Program next(second, toRun(second, folder.path()));
    next.start();
    QVERIFY2(next.waitForOutput("running for"), next.errorOutput().constData());
}

// At sign-in the hooks can be faster than the logon entries.
void ProgramsTest::theTrayTakesOver_data()
{
    QTest::addColumn<QString>("headless");
    QTest::addColumn<QString>("tray");
    QTest::addColumn<App>("app");
    QTest::newRow("reporter") << kReporter << kReporterTray << App::Reporter;
    QTest::newRow("collector") << kCollector << kCollectorTray << App::Collector;
}

// As its settings window has it done for a new port: a new process, in the same folder.
void ProgramsTest::theCollectorStartsAgain()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    Program first(kCollectorTray, toRun(kCollectorTray, folder.path()));
    first.start();
    QVERIFY2(first.waitForOutput("running for"), first.errorOutput().constData());
    const auto answer =
        askProgram(paths, App::Collector, {{"do", "restart"}}, std::chrono::seconds(30));
    QVERIFY(answer && answer->value(QLatin1String("ok")).toBool());
    QVERIFY(first.process().state() == QProcess::NotRunning || first.process().waitForFinished());
    QCOMPARE(first.process().exitCode(), 0);
    std::optional<QJsonObject> status;
    QTRY_VERIFY_WITH_TIMEOUT(
        (status = askProgram(paths, App::Collector, {{"do", "status"}}, std::chrono::seconds(1))),
        60000);
    const bool isTheTray = status->value(QLatin1String("tray")).toBool();
    // It is nobody's child, so it has to be ended here.
    askProgram(paths, App::Collector, {{"do", "stop"}}, std::chrono::seconds(30));
    InstanceLock lock(paths, App::Collector);
    bool ended = false;
    QTRY_VERIFY_WITH_TIMEOUT(ended = ended || lock.take() == InstanceLock::Result::Taken, 60000);
    QVERIFY(isTheTray);
}

void ProgramsTest::theTrayTakesOver()
{
    QFETCH(QString, headless);
    QFETCH(QString, tray);
    QFETCH(App, app);
    const TestFolder folder;
    Program first(headless, toRun(headless, folder.path()));
    first.start();
    QVERIFY2(first.waitForOutput("running for"), first.errorOutput().constData());
    Program second(tray, toRun(tray, folder.path()));
    second.start();
    QVERIFY2(second.waitForOutput("running for"), second.errorOutput().constData());
    QVERIFY(first.process().state() == QProcess::NotRunning || first.process().waitForFinished());
    QCOMPARE(first.process().exitStatus(), QProcess::NormalExit);
    QCOMPARE(first.process().exitCode(), 0);
    const auto status =
        askProgram(AppPaths(folder.path()), app, {{"do", "status"}}, std::chrono::seconds(30));
    QVERIFY(status);
    QCOMPARE(status->value(QLatin1String("pid")).toInteger(), second.process().processId());
    QCOMPARE(status->value(QLatin1String("tray")), QJsonValue(true));
}

// With a logon entry, hooks bring up the program with the icon.
void ProgramsTest::hooksStartTheLogonEntry()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Reporter)));
    QFile start(paths.reporterStartFile());
    QVERIFY(start.open(QIODevice::WriteOnly));
    start.write(QJsonDocument(QJsonObject{{"program", Program(kReporterTray).process().program()}})
                    .toJson());
    start.close();

    Program hook(kHook, {"--data", folder.path(), "--agent", "claude"});
    QVERIFY(hook.run("{\"hook_event_name\":\"Stop\",\"session_id\":\"a\"}"));
    QCOMPARE(hook.output(), QByteArray());
    std::optional<QJsonObject> status;
    QTRY_VERIFY_WITH_TIMEOUT(
        (status = askProgram(paths, App::Reporter, {{"do", "status"}}, std::chrono::seconds(1))),
        60000);
    const qint64 pid = status->value(QLatin1String("pid")).toInteger();
    const bool isTheTray = status->value(QLatin1String("tray")).toBool();
    // It is nobody's child, so it has to be ended here.
    askProgram(paths, App::Reporter, {{"do", "stop"}}, std::chrono::seconds(30));
    InstanceLock lock(paths, App::Reporter);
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
    for (const QString &name : {kReporter, kCollector}) {
        Program program(name, {"--data", folder.path(), "autostart", "on"});
        QVERIFY(program.run());
        QCOMPARE(program.process().exitCode(), 1);
        QVERIFY2(program.errorOutput().contains("test copy"), program.errorOutput());
        Program wrong(name, {"--data", folder.path(), "autostart", "perhaps"});
        QVERIFY(wrong.run());
        QCOMPARE(wrong.process().exitCode(), 2);
    }
}

void ProgramsTest::stopsWhenAsked_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow("reporter") << kReporter;
    QTest::newRow("collector") << kCollector;
#ifndef Q_OS_WIN // where the tray programs have no console to be asked through
    QTest::newRow("reporter tray") << kReporterTray;
    QTest::newRow("collector tray") << kCollectorTray;
    QTest::newRow("ui") << kUi;
#endif
}

void ProgramsTest::stopsWhenAsked()
{
    QFETCH(QString, name);
    const TestFolder folder;
    Program program(name, toRun(name, folder.path()));
    program.start();
    QVERIFY2(waitUntilRunning(program, name, folder.path()), program.errorOutput().constData());
    QVERIFY(program.stop());
    QCOMPARE(program.process().exitStatus(), QProcess::NormalExit);
    QCOMPARE(program.process().exitCode(), 0);
}

// As a setup does it before it replaces the programs.
void ProgramsTest::stopsByCommand_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("stopper");
    QTest::addColumn<QString>("command");
    QTest::newRow("reporter") << kReporterTray << kReporter << QStringLiteral("stop");
    QTest::newRow("collector") << kCollector << kCollector << QStringLiteral("stop");
    QTest::newRow("collector with its icon")
        << kCollectorTray << kCollector << QStringLiteral("stop");
    QTest::newRow("ui") << kUi << kUi << QStringLiteral("quit");
}

void ProgramsTest::stopsByCommand()
{
    QFETCH(QString, name);
    QFETCH(QString, stopper);
    QFETCH(QString, command);
    const TestFolder folder;
    Program runs(name, toRun(name, folder.path()));
    runs.start();
    QVERIFY2(waitUntilRunning(runs, name, folder.path()), runs.errorOutput().constData());
    for (int time = 0; time < 2; ++time) { // the second time there is none
        Program stop(stopper, {QStringLiteral("--data"), folder.path(), command});
        QVERIFY(stop.run());
        QVERIFY2(stop.process().exitCode() == 0, stop.errorOutput().constData());
        QVERIFY(runs.process().state() == QProcess::NotRunning || runs.process().waitForFinished());
        QCOMPARE(runs.process().exitStatus(), QProcess::NormalExit);
        QCOMPARE(runs.process().exitCode(), 0);
    }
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

    Program app(kReporterTray, toRun(kReporterTray, folder.path()));
    app.start();
    QVERIFY2(waitUntilRunning(app, kReporterTray, folder.path()), app.errorOutput().constData());
    // Until it answers: one that is still starting may take longer than the end of the app waits
    // for it (CollectorStarter's own tests stop one of those).
    QTRY_VERIFY_WITH_TIMEOUT(
        askProgram(paths, App::Collector, {{"do", "status"}}, std::chrono::seconds(1))
            .value_or(QJsonObject())
            .value("ok")
            .toBool(),
        60000);

    Program stop(kReporter, {QStringLiteral("--data"), folder.path(), QStringLiteral("stop")});
    QVERIFY(stop.run());
    QVERIFY2(stop.process().exitCode() == 0, stop.errorOutput().constData());
    QVERIFY(app.process().state() == QProcess::NotRunning || app.process().waitForFinished());
    QCOMPARE(app.process().exitCode(), 0);
    QVERIFY(!isProgramRunning(paths, App::Collector));
    // It was asked to stop, and closed its database.
    QVERIFY(!QFile::exists(
        QDir(paths.dataFolder(App::Collector)).filePath(QStringLiteral("collector.db-wal"))));
}

void ProgramsTest::keepsItsFilesInOneFolder()
{
    const QTemporaryDir home;
    const QTemporaryDir folder;
    {
        Program test(kReporter, toRun(kReporter, folder.path()), home.path());
        test.start();
        QVERIFY2(test.waitForOutput("running for"), test.errorOutput().constData());
        QCOMPARE(contents(home.path()), QStringList());
        QCOMPARE(contents(folder.path()), QStringList{QStringLiteral("reporter")});

        // The installed copy runs beside it, in the home folder.
        Program installed(kReporter, {QStringLiteral("run")}, home.path());
        installed.start();
        QVERIFY2(installed.waitForOutput("running for"), installed.errorOutput().constData());
        QCOMPARE(contents(home.path()), QStringList{QStringLiteral(".highraven")});
    }
}

void ProgramsTest::collectorTellsItsStatus()
{
    const TestFolder folder;
    const AppPaths paths(folder.path());
    const QStringList status{QStringLiteral("--data"), folder.path(), QStringLiteral("status")};

    Program before(kCollector, status);
    QVERIFY(before.run());
    QCOMPARE(before.process().exitCode(), 1);
    QVERIFY2(before.output().startsWith("not running"), before.output());
    QVERIFY2(before.output().contains("pairing.json"), before.output()); // why

    Program collector(kCollector, toRun(kCollector, folder.path()));
    collector.start();
    QVERIFY2(collector.waitForOutput("running for"), collector.errorOutput().constData());
    Program during(kCollector, status);
    QVERIFY(during.run());
    QCOMPARE(during.process().exitCode(), 0);
    const QByteArray said = during.output();
    QVERIFY2(said.startsWith("running: \"") && said.contains("version " + QByteArray(kVersion)),
             said);
    QVERIFY2(said.contains("0 sessions"), said);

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
        kCollector,
        QStringList{QStringLiteral("--data"), folder.path(), QStringLiteral("service")} + command);
    QVERIFY(program.run());
    const QByteArray said = program.output() + program.errorOutput();
    QVERIFY2(program.process().exitCode() == exitCode, said);
    QVERIFY2(said.contains(says), said);
    QCOMPARE(contents(folder.path()), QStringList());
}

QTEST_GUILESS_MAIN(ProgramsTest)
#include "tst_programs.moc"
