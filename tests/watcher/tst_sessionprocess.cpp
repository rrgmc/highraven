// Which process runs a session, from the ones above its hook.
#include "HookEvents.h"
#include "watcher/AgentEvent.h"

#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

class SessionProcessTest : public QObject
{
    Q_OBJECT

private slots:
    void whichOneItIs_data();
    void whichOneItIs();
    void whetherInATerminal_data();
    void whetherInATerminal();
    void notInAnotherPlace();
    void anOldHookSaysNothing();
    void keepsThemInTheSpool();
};

void SessionProcessTest::whichOneItIs_data()
{
    // The nearest first. The number of the one that it is, or what is said instead.
    QTest::addColumn<QString>("agent");
    QTest::addColumn<QStringList>("above");
    QTest::addColumn<QString>("found");
    const auto row = [](const char *name, const QString &agent, const QStringList &above,
                        const QString &found) { QTest::newRow(name) << agent << above << found; };

    const QString cmd = u"C:\\Windows\\System32\\cmd.exe"_s;
    row("a terminal", u"claude"_s, {u"C:\\Users\\me\\.local\\bin\\claude.exe"_s, cmd}, u"0"_s);
    row("the desktop app", u"claude"_s,
        {u"C:\\x\\claude-code\\2.1.352\\claude.exe"_s,
         u"C:\\Program Files\\WindowsApps\\Claude_1\\app\\Claude.exe"_s},
        u"0"_s);
    row("after an update", u"claude"_s,
        {u"C:\\Users\\me\\.local\\bin\\claude.exe.old.1766000000"_s, cmd}, u"0"_s);
    row("a file with a version's name", u"claude"_s,
        {u"/home/me/.local/share/claude/versions/2.1.353"_s, u"/usr/bin/zsh"_s}, u"0"_s);
    row("behind shells", u"claude"_s,
        {u"C:\\Git\\usr\\bin\\bash.exe"_s, cmd, u"C:\\Users\\me\\.local\\bin\\claude.exe"_s},
        u"2"_s);
    row("a session that runs another", u"claude"_s,
        {u"/opt/claude"_s, u"/bin/bash"_s, u"/opt/claude"_s}, u"0"_s);
    // The one above node would be another session.
    row("a program between", u"claude"_s, {u"/usr/bin/node"_s, u"/bin/bash"_s, u"/opt/claude"_s},
        u"none"_s);
    row("by hand", u"claude"_s, {u"/bin/bash"_s, u"/usr/bin/tmux"_s}, u"none"_s);
    row("nothing above", u"claude"_s, {}, u"not said"_s);
    row("the agent is gone", u"claude"_s, {u"/bin/sh"_s}, u"not said"_s);
    row("the system got it", u"claude"_s, {u"/bin/sh"_s, u"/usr/lib/systemd/systemd"_s},
        u"not said"_s);

    const QString codex = u"C:\\Users\\me\\AppData\\Local\\Codex\\bin\\codex.exe"_s;
    const QString shell = u"C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe"_s;
    const QString shared = u"\\\\?\\C:\\Users\\me\\.codex\\packages\\app-server-daemon\\releases\\"
                           "0.179.0\\bin\\codex.exe"_s;
    row("Codex's app", u"codex"_s, {shell, codex, u"C:\\x\\ChatGPT.exe"_s}, u"1"_s);
    row("codex exec", u"codex"_s, {u"/bin/sh"_s, u"/usr/bin/codex"_s, u"/bin/zsh"_s}, u"1"_s);
    row("the terminals' shared process", u"codex"_s, {shell, shared}, u"none"_s);
    row("while what started it runs", u"codex"_s, {shell, codex, codex, shell}, u"none"_s);
    row("by its folder", u"codex"_s, {shell, shared, shell}, u"none"_s);
    row("which the system got", u"codex"_s, {u"/usr/bin/codex"_s, u"/sbin/init"_s}, u"none"_s);
    const QString agy = u"C:\\Users\\me\\AppData\\Local\\agy\\bin\\agy.exe"_s;
    const QString server = u"C:\\Users\\me\\AppData\\Local\\Programs\\Antigravity\\resources\\"
                           "bin\\language_server.exe"_s;
    row("Antigravity's command line", u"antigravity"_s, {cmd, agy, shell}, u"1"_s);
    row("Antigravity's app", u"antigravity"_s, {cmd, server, u"C:\\x\\Antigravity.exe"_s}, u"1"_s);
    row("Antigravity on a Mac", u"antigravity"_s,
        {u"/bin/sh"_s, u"/x/language_server_macos_arm"_s, u"/x/Antigravity"_s}, u"1"_s);
    row("its terminals' shared server", u"antigravity"_s, {cmd, agy, agy, shell}, u"none"_s);
    row("which outlived its terminal", u"antigravity"_s, {cmd, agy}, u"none"_s);
    row("Claude's hook in Codex", u"claude"_s, {shell, codex, shell}, u"none"_s);
}

void SessionProcessTest::whichOneItIs()
{
    QFETCH(QString, agent);
    QFETCH(QStringList, above);
    QFETCH(QString, found);
    HandOver event = agent == "antigravity"_L1 ? antigravityHook(1, u"Stop"_s) : hook(1, u"Stop"_s);
    event.agent = agent;
    event.processPlace = processPlace();
    for (int i = 0; i < above.size(); ++i)
        event.processes.append({100 + i, u"t%1"_s.arg(i), above[i]});
    const auto read = readAgentEvent(event);
    QVERIFY(read);
    const SessionProcess &process = read->process;
    if (process.kind != SessionProcess::Kind::Known) {
        QCOMPARE(process.kind == SessionProcess::Kind::None ? u"none"_s : u"not said"_s, found);
        return;
    }
    QCOMPARE(QString::number(process.process.id - 100), found);
    QCOMPARE(process.process.started, u"t"_s + found);
    QCOMPARE(process.process.place, processPlace());
}

void SessionProcessTest::whetherInATerminal_data()
{
    QTest::addColumn<QStringList>("above"); // the session's process
    QTest::addColumn<bool>("isInTerminal");
    const QString shell = u"C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe"_s;
    const QString terminal = u"C:\\Program Files\\WindowsApps\\T_1\\WindowsTerminal.exe"_s;
    const QString desktop = u"C:\\Windows\\explorer.exe"_s;
    QTest::newRow("Windows Terminal") << QStringList{shell, terminal, desktop} << true;
    QTest::newRow("as a tab of its own") << QStringList{terminal} << true;
    QTest::newRow("a program between")
        << QStringList{u"C:\\x\\task.exe"_s, shell, terminal} << true;
    QTest::newRow("a classic console")
        << QStringList{u"C:\\Windows\\System32\\conhost.exe"_s} << true;
    QTest::newRow("from the start menu") << QStringList{shell, desktop} << true;
    QTest::newRow("the desktop app")
        << QStringList{u"C:\\Program Files\\WindowsApps\\Claude_1\\app\\Claude.exe"_s, desktop}
        << false;
    QTest::newRow("an editor") << QStringList{shell, u"C:\\x\\Code.exe"_s, desktop} << false;
    QTest::newRow("not known") << QStringList{shell} << false;
    QTest::newRow("nothing") << QStringList() << false;
}

void SessionProcessTest::whetherInATerminal()
{
    QFETCH(QStringList, above);
    HandOver event = hook(1, u"Stop"_s);
    event.processPlace = processPlace();
    event.processes = {{100, u"t"_s, u"C:\\Users\\me\\.local\\bin\\claude.exe"_s}};
    for (const QString &program : std::as_const(above))
        event.processes.append({200, u"t"_s, program});
    const SessionProcess process = readAgentEvent(event)->process;
    QCOMPARE(process.kind, SessionProcess::Kind::Known);
    QTEST(process.inTerminal, "isInTerminal");
}

// A container has IDs of its own, which are other processes here.
void SessionProcessTest::notInAnotherPlace()
{
    HandOver event = hook(1, u"Stop"_s);
    event.processes = {{100, u"t"_s, u"/opt/claude"_s}};
    event.processPlace = processPlace() + u" elsewhere"_s;
    QCOMPARE(readAgentEvent(event)->process.kind, SessionProcess::Kind::None);
}

void SessionProcessTest::anOldHookSaysNothing()
{
    QCOMPARE(readAgentEvent(hook(1, u"Stop"_s))->process.kind, SessionProcess::Kind::NotSaid);
    const auto old = HandOver::fromJson(
        R"({"id":"0000000000000000000000000000000a","at":"2026-12-18T09:00:00Z","input":{}})");
    QVERIFY(old);
    QVERIFY(old->processes.isEmpty());
}

void SessionProcessTest::keepsThemInTheSpool()
{
    HandOver event = hook(1, u"Stop"_s);
    event.processes = {{100, u"134253720000000000"_s, u"C:\\x\\claude.exe"_s},
                       {7, u"1@b"_s, u"sh"_s}};
    event.processPlace = u"m pid:[1]"_s;
    const auto read = HandOver::fromJson(event.toJson());
    QVERIFY(read);
    QCOMPARE(read->processes, event.processes);
    QCOMPARE(read->processPlace, event.processPlace);
}

QTEST_GUILESS_MAIN(SessionProcessTest)
#include "tst_sessionprocess.moc"
