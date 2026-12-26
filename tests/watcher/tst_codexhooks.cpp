// Our hooks in a hooks.json of Codex, always in a scratch folder: never in a real one. What is the
// same for every agent is in tst_claudehooks.
#include "support/FakeCodex.h"
#include "support/TestGuard.h"
#include "watcher/CodexHooks.h"
#include "watcher/CodexServer.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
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
const QString kHook = u"C:/Program Files/It's High Raven/highraven-hook.exe"_s;
const QString kRuns = u"& 'C:\\Program Files\\It''s High Raven\\highraven-hook.exe'"_s;
const QString kExe = u".exe"_s;
#else
const QString kHook = u"/opt/it's high raven/highraven-hook"_s;
const QString kRuns = u"'/opt/it'\\''s high raven/highraven-hook'"_s;
const QString kExe;
#endif

// How people keep theirs.
const QByteArray kTheirs = R"json({ "note" : "mine",
  "hooks" : {
    "PreToolUse" : [ { "matcher" : "Bash", "hooks" : [
        {"type" : "command", "command" : "check-command --strict", "timeout" : 5} ] } ],
    "Stop" : [ {"hooks" : [ {"type":"command","command":"echo done"} ] } ]
  }, "zeta": 1.50 }
)json";

struct Entry {
    QString matcher;
    QJsonObject entry;
};

QList<Entry> entriesOf(const QByteArray &text, const QString &event)
{
    QList<Entry> entries;
    const QJsonArray groups = QJsonDocument::fromJson(text).object()["hooks"_L1][event].toArray();
    for (const QJsonValue group : groups) {
        for (const QJsonValue entry : group["hooks"_L1].toArray())
            entries.append({group["matcher"_L1].toString(), entry.toObject()});
    }
    return entries;
}

} // namespace

class CodexHooksTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void writesANewFile();
    void leavesTheRestAsItIs();
    void commands_data();
    void commands();
    void readsOnesWrittenByHand();
#ifdef Q_OS_WIN
    void refusesADoubleQuote();
#endif
    void runsInTheShell();
    void trust_data();
    void trust();
    void trustOfAnotherFolder();
    void listOfTasks();
    void asksInVain();

private:
    QString file() const { return m_folder->filePath(u"hooks.json"_s); }
    QByteArray read() const
    {
        QFile hooks(file());
        return hooks.open(QIODevice::ReadOnly) ? hooks.readAll() : QByteArray();
    }
    void write(const QString &name, const QByteArray &text) const
    {
        QFile out(m_folder->filePath(name));
        if (!out.open(QIODevice::WriteOnly) || out.write(text) != text.size())
            qFatal("cannot write");
    }
    AgentHooks hooks(const QStringList &dataOption = {}) const
    {
        return AgentHooks(codexHooks(), m_folder->path(), {kHook, dataOption});
    }
    // As hooks/list gives them, with one status for all of ours but the first.
    void tellCodex(const QString &first, const QString &others, bool enabled = true) const;

    std::unique_ptr<QTemporaryDir> m_folder;
    QProcessEnvironment m_environment;
};

void CodexHooksTest::init()
{
    testing::guardPrograms();
    m_folder = std::make_unique<QTemporaryDir>();
    m_environment = QProcessEnvironment::systemEnvironment();
    QVERIFY(highraven::testing::putFakeCodex(m_folder->path(), m_environment));
}

void CodexHooksTest::writesANewFile()
{
    AgentHooks hooks = this->hooks();
    QCOMPARE(hooks.state(), State::Absent);
    const auto result = hooks.install();
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QVERIFY(result.changed);
    QCOMPARE(hooks.state(), State::Installed);
    const QByteArray text = read();
    const QJsonObject events = QJsonDocument::fromJson(text).object()["hooks"_L1].toObject();
    QStringList names = events.keys();
    names.sort();
    QCOMPARE(names, QStringList({u"Interrupt"_s, u"PermissionRequest"_s, u"PostModelRequest"_s,
                                 u"PostToolUse"_s, u"PreCompact"_s, u"PreToolUse"_s,
                                 u"SessionEnd"_s, u"SessionStart"_s, u"Stop"_s, u"SubagentStart"_s,
                                 u"SubagentStop"_s, u"UserPromptSubmit"_s}));
    for (const QString &name : std::as_const(names)) {
        const QList<Entry> entries = entriesOf(text, name);
        QCOMPARE(entries.size(), 1);
        const QJsonObject entry = entries.first().entry;
        QCOMPARE(entry["type"_L1].toString(), u"command"_s);
        QCOMPARE(entry["command"_L1].toString(),
                 kRuns + u" --agent codex"_s +
                     (name == "SessionEnd"_L1 ? u" --spool-first"_s : QString()));
        // The others have to arrive in their order.
        QCOMPARE(entry["async"_L1].toBool(), name == "PostModelRequest"_L1);
        // Nothing waits for a hook before a tool, unless that tool asks me.
        QCOMPARE(entries.first().matcher,
                 name == "PreToolUse"_L1 ? u"^request_user_input"_s : QString());
    }
    QVERIFY(!hooks.install().changed); // which would ask for trust again
    QCOMPARE(read(), text);
}

void CodexHooksTest::leavesTheRestAsItIs()
{
    write(u"hooks.json"_s, kTheirs);
    AgentHooks hooks = this->hooks();
    const auto result = hooks.install();
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QVERIFY(!result.backup.isEmpty());
    QFile backup(result.backup);
    QVERIFY(backup.open(QIODevice::ReadOnly));
    QCOMPARE(backup.readAll(), kTheirs);
    backup.close();

    const QByteArray text = read();
    QCOMPARE(entriesOf(text, u"PreToolUse"_s).size(), 2);
    QCOMPARE(entriesOf(text, u"PreToolUse"_s)[0].matcher, u"Bash"_s);
    QCOMPARE(entriesOf(text, u"PreToolUse"_s)[0].entry["timeout"_L1].toInt(), 5);
    QCOMPARE(entriesOf(text, u"Stop"_s)[0].entry["command"_L1].toString(), u"echo done"_s);
    QVERIFY(text.contains(R"("zeta": 1.50)"));

    const auto removed = hooks.uninstall();
    QVERIFY2(removed.changed, qPrintable(removed.error));
    QCOMPARE(hooks.state(), State::Absent);
    const QByteArray after = read();
    QVERIFY(!after.contains("highraven"));
    QCOMPARE(QJsonDocument::fromJson(after), QJsonDocument::fromJson(kTheirs));
    QVERIFY(after.contains(R"("zeta": 1.50)"));
}

void CodexHooksTest::commands_data()
{
    QTest::addColumn<QStringList>("words");
    QTest::newRow("plain") << QStringList{u"hook"_s, u"--agent"_s, u"codex"_s};
    QTest::newRow("a space") << QStringList{u"/a b/hook"_s, u"my work"_s};
    QTest::newRow("single quotes") << QStringList{u"/it's/'hook'"_s, u"'"_s, u"''"_s};
    QTest::newRow("what a shell would take")
        << QStringList{u"hook"_s, u"a$b"_s, u"c;d"_s, u"e`f"_s, u"(g)"_s, u"%h%"_s, u"i&j"_s};
    QTest::newRow("empty") << QStringList{u"hook"_s, QString(), u"x"_s};
    QTest::newRow("other letters") << QStringList{u"/João/hook"_s, u"日本"_s};
}

void CodexHooksTest::commands()
{
    QFETCH(QStringList, words);
    const auto command = codexCommand(words, nullptr);
    QVERIFY(command);
    QCOMPARE(codexWords(*command), words);
}

// Such as by someone who has followed the documents.
void CodexHooksTest::readsOnesWrittenByHand()
{
    const QByteArray entry =
        R"({"type":"command","command":"\"/my place/highraven-hook\" --agent codex"})";
    write(u"hooks.json"_s, R"({"hooks":{"Stop":[{"hooks":[)" + entry + "]}]}}");
    AgentHooks hooks = this->hooks();
    QCOMPARE(hooks.state(), State::Outdated);
    QVERIFY(hooks.install().error.isEmpty());
    QCOMPARE(entriesOf(read(), u"Stop"_s).size(), 1);
    QCOMPARE(hooks.state(), State::Installed);
}

#ifdef Q_OS_WIN
void CodexHooksTest::refusesADoubleQuote()
{
    AgentHooks hooks(codexHooks(), m_folder->path(), {kHook, {u"--data"_s, u"the \"office\""_s}});
    QVERIFY(hooks.install().error.contains("double quote"_L1));
    QCOMPARE(read(), QByteArray());
}
#endif

// The shell itself, with a program in a folder with a space and a quote in its name.
void CodexHooksTest::runsInTheShell()
{
    const QString folder = m_folder->filePath(u"it's a place"_s);
    QVERIFY(QDir().mkpath(folder));
    const QString program = folder + u"/codex"_s + kExe;
    QVERIFY(QFile::copy(m_folder->filePath(u"bin/codex"_s) + kExe, program));
    const auto command =
        codexCommand({QDir::toNativeSeparators(program), u"app-server"_s, u"a 'b' $c"_s}, nullptr);
    QVERIFY(command);
    QProcess shell;
#ifdef Q_OS_WIN
    shell.start(u"powershell.exe"_s,
                {u"-NoProfile"_s, u"-NonInteractive"_s, u"-Command"_s, *command});
#else
    shell.start(u"/bin/sh"_s, {u"-c"_s, *command});
#endif
    QVERIFY(shell.waitForStarted());
    shell.write("{\"id\":1,\"method\":\"initialize\"}\n");
    shell.closeWriteChannel();
    QVERIFY(shell.waitForFinished(60000));
    QCOMPARE(shell.exitCode(), 0);
    QVERIFY(shell.readAllStandardOutput().contains(R"("id":1)"));
}

void CodexHooksTest::tellCodex(const QString &first, const QString &others, bool enabled) const
{
    QJsonArray list;
    const QJsonObject events = QJsonDocument::fromJson(read()).object()["hooks"_L1].toObject();
    for (const QString &event : events.keys()) {
        for (const Entry &entry : entriesOf(read(), event)) {
            list.append(QJsonObject{{"command"_L1, entry.entry["command"_L1]},
                                    {"sourcePath"_L1, QDir::toNativeSeparators(file())},
                                    {"enabled"_L1, enabled},
                                    {"trustStatus"_L1, list.isEmpty() ? first : others}});
        }
    }
    // Somebody else's, which is none of our business.
    list.append(QJsonObject{{"command"_L1, "echo done"_L1},
                            {"sourcePath"_L1, QDir::toNativeSeparators(file())},
                            {"enabled"_L1, true},
                            {"trustStatus"_L1, "untrusted"_L1}});
    write(u"hooks"_s, QJsonDocument(list).toJson(QJsonDocument::Compact));
}

void CodexHooksTest::trust_data()
{
    QTest::addColumn<QString>("first");
    QTest::addColumn<QString>("others");
    QTest::addColumn<bool>("enabled");
    QTest::addColumn<QString>("says");
    QTest::newRow("all") << u"trusted"_s << u"trusted"_s << true << QString();
    QTest::newRow("by the company") << u"managed"_s << u"managed"_s << true << QString();
    QTest::newRow("none") << u"untrusted"_s << u"untrusted"_s << true << u"skips 12 of 12"_s;
    QTest::newRow("one has changed") << u"modified"_s << u"trusted"_s << true << u"skips 1 of 12"_s;
    QTest::newRow("turned off") << u"trusted"_s << u"trusted"_s << false
                                << u"12 of 12 are turned off"_s;
}

void CodexHooksTest::trust()
{
    QFETCH(QString, first);
    QFETCH(QString, others);
    QFETCH(bool, enabled);
    QFETCH(QString, says);
    AgentHooks hooks = this->hooks();
    QVERIFY(hooks.install().error.isEmpty());
    tellCodex(first, others, enabled);
    const QString said = codexTrust(hooks, m_environment);
    if (says.isEmpty())
        QCOMPARE(said, QString());
    else
        QVERIFY2(said.contains(says), qPrintable(said));
    QFile home(m_folder->filePath(u"home"_s));
    QVERIFY(home.open(QIODevice::ReadOnly));
    QCOMPARE(QFileInfo(QString::fromUtf8(home.readAll())).canonicalFilePath(),
             QFileInfo(m_folder->path()).canonicalFilePath());
}

void CodexHooksTest::trustOfAnotherFolder()
{
    AgentHooks hooks = this->hooks();
    QVERIFY(hooks.install().error.isEmpty());
    write(u"hooks"_s, "[]");
    QVERIFY(codexTrust(hooks, m_environment).contains("does not see them"_L1));
}

void CodexHooksTest::listOfTasks()
{
    const QString folder = m_folder->path();
    QString error;
    QCOMPARE(codexKeepsTasks(folder, m_environment, &error), std::optional(false)); // not said
    for (const bool on : {true, false}) {
        QVERIFY2(setCodexKeepsTasks(folder, on, m_environment, &error), qPrintable(error));
        QCOMPARE(codexKeepsTasks(folder, m_environment, &error), std::optional(on));
    }
    write(u"refuse"_s, "");
    QElapsedTimer time;
    time.start();
    QVERIFY(!setCodexKeepsTasks(folder, true, m_environment, &error));
    QCOMPARE(error, u"the file is broken"_s);
    QVERIFY(time.elapsed() < 9000); // an error is an answer, and no limit has to end it
    QCOMPARE(codexKeepsTasks(folder, m_environment, &error), std::optional(false));
}

void CodexHooksTest::asksInVain()
{
    const AgentHooks hooks = this->hooks();
    QProcessEnvironment nothing;
    nothing.insert(u"PATH"_s, m_folder->filePath(u"empty"_s));
#ifdef Q_OS_WIN
    QVERIFY(codexTrust(hooks, nothing).contains("codex was not found"_L1));
#endif
    // One that knows nothing of it.
    QVERIFY(QFile::remove(m_folder->filePath(u"bin/codex"_s) + kExe));
    QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(),
                        m_folder->filePath(u"bin/codex"_s) + kExe));
    QVERIFY(codexTrust(hooks, m_environment).contains("is not known"_L1));
}

QTEST_GUILESS_MAIN(CodexHooksTest)
#include "tst_codexhooks.moc"
