// Our hooks in Antigravity's hooks.json, always in a scratch folder: never in a real one. What is
// the same for every agent is in tst_claudehooks.
#include "reporter/AntigravityHooks.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace highraven;
using namespace Qt::StringLiterals;
using State = AgentHooks::State;

namespace
{

#ifdef Q_OS_WIN
const QString kHook = u"C:/Program Files/High Raven/highraven-hook.exe"_s;
const QString kRuns = u"\"C:\\Program Files\\High Raven\\highraven-hook.exe\""_s;
const QString kExe = u".exe"_s;
#else
const QString kHook = u"/opt/high raven/highraven-hook"_s;
const QString kRuns = u"'/opt/high raven/highraven-hook'"_s;
const QString kExe;
#endif

// Groups of others, one of which has the name that other agents give all of theirs.
const QByteArray kTheirs =
    "{ \"lint\" : { \"enabled\" : false,\n"
    "    \"PreToolUse\" : [ { \"matcher\" : \"run_command\", \"hooks\" : [\n"
    "        {\"type\" : \"command\", \"command\" : \"check --strict\", \"timeout\" : 5} ] } ] },\n"
    "  \"hooks\" : { \"Stop\" : [ {\"type\":\"command\",\"command\":\"echo done\"} ] },\n"
    "  \"note\": 1.50 }\n";

QJsonObject ourGroup(const QByteArray &text)
{
    return QJsonDocument::fromJson(text).object()["highraven"_L1].toObject();
}

} // namespace

class AntigravityHooksTest : public QObject
{
    Q_OBJECT

private slots:
    void init() { m_folder = std::make_unique<QTemporaryDir>(); }
    void writesANewFile();
    void leavesTheRestAsItIs();
    void leavesABrokenFileAlone_data();
    void leavesABrokenFileAlone();
    void aGroupThatIsTurnedOff();
    void anotherEntryInOurGroup();
    void putsOldOnesRight();
    void besideATestCopy();
    void commands_data();
    void commands();
#ifdef Q_OS_WIN
    void refusesWhatTheShellWouldChange();
#endif
    void runsInTheShell();

private:
    QByteArray read() const
    {
        QFile hooks(m_folder->filePath(u"hooks.json"_s));
        return hooks.open(QIODevice::ReadOnly) ? hooks.readAll() : QByteArray();
    }
    void write(const QByteArray &text) const
    {
        QFile out(m_folder->filePath(u"hooks.json"_s));
        if (!out.open(QIODevice::WriteOnly) || out.write(text) != text.size())
            qFatal("cannot write");
    }
    AgentHooks hooks(const QStringList &dataOption = {}, const QString &account = u"work"_s) const
    {
        return AgentHooks(antigravityHooks(), m_folder->path(), {kHook, account, dataOption});
    }

    std::unique_ptr<QTemporaryDir> m_folder;
};

void AntigravityHooksTest::writesANewFile()
{
    AgentHooks hooks = this->hooks();
    QCOMPARE(hooks.state(), State::Absent);
    QVERIFY(!hooks.uninstall().changed);
    const auto result = hooks.install();
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QVERIFY(result.changed);
    QCOMPARE(hooks.state(), State::Installed);
    QCOMPARE(hooks.account(), u"work"_s);
    const QByteArray text = read();
    const QJsonObject group = ourGroup(text);
    QStringList names = group.keys();
    names.sort();
    QCOMPARE(names, QStringList({u"PostToolUse"_s, u"PreInvocation"_s, u"PreToolUse"_s,
                                 u"SessionStart"_s, u"Stop"_s}));
    for (const QString &name : std::as_const(names)) {
        const QJsonArray list = group[name].toArray();
        QCOMPARE(list.size(), 1);
        QJsonObject entry = list.first().toObject();
        if (name.endsWith("ToolUse"_L1)) { // the others have no matcher around them
            QCOMPARE(entry["matcher"_L1].toString(), u"*"_s);
            QCOMPARE(entry["hooks"_L1].toArray().size(), 1);
            entry = entry["hooks"_L1].toArray().first().toObject();
        }
        QCOMPARE(entry["type"_L1].toString(), u"command"_s);
        QCOMPARE(entry["command"_L1].toString(), kRuns + u" --agent antigravity --account work"_s);
        QCOMPARE(entry["timeout"_L1].toInt(), 5); // seconds, for which the session may wait
    }
    QVERIFY(!hooks.install().changed);
    QCOMPARE(read(), text);

    QVERIFY(hooks.uninstall().changed);
    QCOMPARE(QJsonDocument::fromJson(read()).object(), QJsonObject());
}

void AntigravityHooksTest::leavesTheRestAsItIs()
{
    write(kTheirs);
    AgentHooks hooks = this->hooks();
    const auto result = hooks.install();
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QFile backup(result.backup);
    QVERIFY(backup.open(QIODevice::ReadOnly));
    QCOMPARE(backup.readAll(), kTheirs);
    backup.close();
    QJsonObject rest = QJsonDocument::fromJson(read()).object();
    rest.remove("highraven"_L1);
    QCOMPARE(rest, QJsonDocument::fromJson(kTheirs).object());

    QVERIFY(hooks.uninstall().changed);
    QCOMPARE(QJsonDocument::fromJson(read()), QJsonDocument::fromJson(kTheirs));
    QVERIFY(read().contains("\"note\": 1.50"));
    QVERIFY(read().contains("{ \"lint\" : { \"enabled\" : false,"));
}

void AntigravityHooksTest::leavesABrokenFileAlone_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::newRow("cut off") << QByteArray("{\"lint\": {");
    QTest::newRow("with a comment") << QByteArray("{\n  // mine\n  \"lint\": {}\n}\n");
    QTest::newRow("a list") << QByteArray("[]");
    QTest::newRow("our group is a text") << QByteArray("{\"highraven\": \"on\"}");
    QTest::newRow("our group twice") << QByteArray("{\"highraven\": {}, \"highraven\": {}}");
    QTest::newRow("an event of another shape") << QByteArray("{\"highraven\": {\"Stop\": {}}}");
}

void AntigravityHooksTest::leavesABrokenFileAlone()
{
    QFETCH(QByteArray, text);
    write(text);
    AgentHooks hooks = this->hooks();
    for (const auto &result : {hooks.install(), hooks.uninstall()}) {
        QVERIFY(!result.changed);
        QVERIFY(result.error.contains("was not changed"_L1));
    }
    QCOMPARE(read(), text);
    QCOMPARE(hooks.state(), State::Unreadable);
    QCOMPARE(QDir(m_folder->path()).entryList(QDir::Files).size(), 1);
}

// In Antigravity, or by hand: that is my choice, so it stays until the group goes.
void AntigravityHooksTest::aGroupThatIsTurnedOff()
{
    AgentHooks hooks = this->hooks();
    QVERIFY(hooks.install().changed);
    QCOMPARE(antigravityTrust(hooks), QString());
    QByteArray text = read();
    text.replace("\"SessionStart\"", "\"enabled\": false, \"SessionStart\"");
    write(text);
    QCOMPARE(hooks.state(), State::Installed);
    QVERIFY(!hooks.install().changed);
    QVERIFY(antigravityTrust(hooks).contains("turned off"_L1));
    QVERIFY(hooks.uninstall().changed);
    QCOMPARE(QJsonDocument::fromJson(read()).object(), QJsonObject());
}

void AntigravityHooksTest::anotherEntryInOurGroup()
{
    const QByteArray theirs = "{\"highraven\": {\"enabled\": true, "
                              "\"Stop\": [{\"type\":\"command\",\"command\":\"echo done\"}]}}";
    write(theirs);
    AgentHooks hooks = this->hooks();
    QCOMPARE(hooks.state(), State::Absent);
    QVERIFY(hooks.install().changed);
    QCOMPARE(ourGroup(read())["Stop"_L1].toArray().size(), 2);
    QVERIFY(hooks.uninstall().changed);
    QCOMPARE(QJsonDocument::fromJson(read()), QJsonDocument::fromJson(theirs));
}

// For an event that has none any more, for some tools only, twice, and with a matcher around it
// where there is none.
void AntigravityHooksTest::putsOldOnesRight()
{
    const QByteArray entry =
        "{\"type\":\"command\",\"command\":\"/old/highraven-hook --agent antigravity\"}";
    write("{\"highraven\": {\"PostInvocation\": [" + entry +
          "], \"PreToolUse\": [{\"matcher\":\"run_command\",\"hooks\":[" + entry +
          "]}], \"Stop\": [" + entry + ',' + entry + "], \"SessionStart\": [{\"hooks\":[" + entry +
          "]}]}}");
    AgentHooks hooks = this->hooks();
    QCOMPARE(hooks.state(), State::Outdated);
    const auto result = hooks.install();
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    const QByteArray mended = read();
    QCOMPARE(hooks.state(), State::Installed);
    QVERIFY(QFile::remove(m_folder->filePath(u"hooks.json"_s)));
    QVERIFY(hooks.install().changed);
    QCOMPARE(ourGroup(mended), ourGroup(read()));
}

void AntigravityHooksTest::besideATestCopy()
{
    AgentHooks installed = hooks();
    AgentHooks test = hooks({u"--data"_s, m_folder->filePath(u"my data"_s)}, u"test"_s);
    QVERIFY(installed.install().changed);
    const QByteArray before = read();
    QVERIFY(test.install().changed);
    QCOMPARE(installed.state(), State::Installed);
    QCOMPARE(test.state(), State::Installed);
    QCOMPARE(test.account(), u"test"_s);
    QCOMPARE(installed.account(), u"work"_s);
    QVERIFY(test.uninstall().changed);
    QCOMPARE(ourGroup(read()), ourGroup(before));
    QCOMPARE(installed.state(), State::Installed);
}

void AntigravityHooksTest::commands_data()
{
    QTest::addColumn<QStringList>("words");
    QTest::newRow("plain") << QStringList{u"hook"_s, u"--agent"_s, u"antigravity"_s};
    QTest::newRow("a space") << QStringList{u"/a b/hook"_s, u"my work"_s};
    QTest::newRow("a backslash at the end") << QStringList{u"hook"_s, u"C:\\my data\\"_s, u"x"_s};
    QTest::newRow("what a shell would take")
        << QStringList{u"hook"_s, u"it's"_s, u"a$b"_s, u"c;d"_s, u"(g)"_s, u"i&j"_s, u"k^l|m"_s};
    QTest::newRow("empty") << QStringList{u"hook"_s, QString(), u"x"_s};
    QTest::newRow("other letters") << QStringList{u"/João/hook"_s, u"日本"_s};
}

void AntigravityHooksTest::commands()
{
    QFETCH(QStringList, words);
    const auto command = antigravityCommand(words, nullptr);
    QVERIFY(command);
    QCOMPARE(antigravityWords(*command), words);
}

#ifdef Q_OS_WIN
void AntigravityHooksTest::refusesWhatTheShellWouldChange()
{
    for (const QString &account : {u"the \"office\""_s, u"%PATH%"_s, u"a\nb"_s})
        QVERIFY(hooks({}, account).install().error.contains("cmd.exe"_L1));
    QCOMPARE(read(), QByteArray());
}
#endif

// The shell itself, with a program in a folder with a space and an ampersand in its name.
void AntigravityHooksTest::runsInTheShell()
{
    const QString folder = m_folder->filePath(u"this & that"_s);
    QVERIFY(QDir().mkpath(folder));
    const QString program = folder + u"/fake"_s + kExe;
    QVERIFY(QFile::copy(QCoreApplication::applicationDirPath() + u"/fake_codex"_s + kExe, program));
    const auto command = antigravityCommand(
        {QDir::toNativeSeparators(program), u"app-server"_s, u"a b&c"_s}, nullptr);
    QVERIFY(command);
    QProcess shell;
#ifdef Q_OS_WIN
    shell.setProgram(u"cmd.exe"_s);
    shell.setNativeArguments(u"/d /s /c \""_s + *command + u'"');
    shell.start();
#else
    shell.start(u"/bin/sh"_s, {u"-c"_s, *command});
#endif
    QVERIFY(shell.waitForStarted());
    shell.write("{\"id\":1,\"method\":\"initialize\"}\n");
    shell.closeWriteChannel();
    QVERIFY(shell.waitForFinished(60000));
    QCOMPARE(shell.exitCode(), 0);
    QVERIFY(shell.readAllStandardOutput().contains("\"id\":1"));
}

QTEST_GUILESS_MAIN(AntigravityHooksTest)
#include "tst_antigravityhooks.moc"
