// Our hooks in a settings.json, always in a scratch folder: never in a real config folder.
#include "platform/core/PrivateFiles.h"
#include "watcher/ClaudeHooks.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using State = AgentHooks::State;

namespace
{

#ifdef _WIN32
const QString kHook = QStringLiteral("C:/Program Files/High Raven/highraven-hook.exe");
#else
const QString kHook = QStringLiteral("/opt/high raven/highraven-hook");
#endif

const QStringList kEvents{
    "SessionStart", "UserPromptSubmit", "PermissionRequest", "Notification", "PostToolUse",
    "Stop",         "StopFailure",      "SubagentStart",     "SubagentStop", "SessionEnd"};

// How people keep theirs: an order of their own, other hooks, and things we know nothing of.
const QByteArray kTheirs = R"json({
  "model": "opus",
  "permissions": { "allow": ["Bash(ls:*)",   "Read"]
}
, "hooks" : {
    "PostToolUse" : [ {
        "matcher" : "Edit|Write",
        "hooks" : [ {"type" : "command", "command" : "prettier --write"} ]
    } ],
    "PreToolUse" : []
},
            "zeta" : 1.50,
            "alpha" : "\u00e9 \/ é"
}
)json";

// Our entries of an event, with the matcher of the group each is in.
QList<std::pair<QString, QJsonObject>> ours(const QByteArray &text, const QString &event)
{
    QList<std::pair<QString, QJsonObject>> entries;
    const QJsonObject root = QJsonDocument::fromJson(text).object();
    for (const QJsonValue group : root["hooks"][event].toArray()) {
        for (const QJsonValue entry : group["hooks"].toArray()) {
            if (entry["command"].toString().contains("highraven-hook"))
                entries.append({group["matcher"].toString(), entry.toObject()});
        }
    }
    return entries;
}

} // namespace

class ClaudeHooksTest : public QObject
{
    Q_OBJECT

private slots:
    void init() { m_folder = std::make_unique<QTemporaryDir>(); }

    void writesANewFile();
    void leavesTheRestAsItIs_data();
    void leavesTheRestAsItIs();
    void changesNothingTheSecondTime();
    void makesABackup();
    void putsWrongOnesRight();
    void leavesATestCopyAlone();
    void readsTheOtherForm();
    void takesOnlyOursOut();
    void refusesWhatItCannotRead_data();
    void refusesWhatItCannotRead();
    void needsTheFolder();
    void followsALink();
    void keepsWhatIsWrittenMeanwhile();

private:
    QString file() const { return m_folder->filePath("settings.json"); }
    void write(const QByteArray &text) const
    {
        QFile settings(file());
        if (!settings.open(QIODevice::WriteOnly) || settings.write(text) != text.size())
            qFatal("cannot write");
    }
    QByteArray read(const QString &path = {}) const
    {
        QFile settings(path.isEmpty() ? file() : path);
        return settings.open(QIODevice::ReadOnly) ? settings.readAll() : QByteArray();
    }
    AgentHooks hooks(const QStringList &dataOption = {}) const
    {
        return AgentHooks(claudeHooks(), m_folder->path(), {kHook, dataOption});
    }
    QStringList backups() const
    {
        return QDir(m_folder->path()).entryList({"*.highraven-backup"}, QDir::Files);
    }

    std::unique_ptr<QTemporaryDir> m_folder;
};

void ClaudeHooksTest::writesANewFile()
{
    QTest::failOnWarning(); // whoever runs the command would see it
    AgentHooks hooks = this->hooks();
    QCOMPARE(hooks.state(), State::Absent);
    const auto result = hooks.install();
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QVERIFY(result.changed);
    QVERIFY(result.backup.isEmpty());
    QCOMPARE(hooks.state(), State::Installed);

    const QByteArray text = read();
    QCOMPARE(QJsonDocument::fromJson(text).object()["hooks"].toObject().size(), kEvents.size());
    for (const QString &event : kEvents) {
        const auto entries = ours(text, event);
        QCOMPARE(entries.size(), 1);
        const QJsonObject entry = entries.first().second;
        QCOMPARE(entry["type"].toString(), QStringLiteral("command"));
        QCOMPARE(entry["command"].toString(), QDir::toNativeSeparators(kHook));
        QCOMPARE(entry["async"], QJsonValue(true));
        QJsonArray arguments{"--agent", "claude"};
        if (event == "SessionEnd")
            arguments.append("--spool-first");
        QCOMPARE(entry["args"].toArray(), arguments);
    }
    QVERIFY(
        text.startsWith("{\n  \"hooks\": {\n    \"SessionStart\": [\n      {\n        \"hooks\""));
    QVERIFY(text.endsWith("\n}\n"));

    QVERIFY(hooks.uninstall().changed);
    QCOMPARE(hooks.state(), State::Absent);
    QVERIFY(!QJsonDocument::fromJson(read()).isNull());
}

void ClaudeHooksTest::leavesTheRestAsItIs_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::newRow("as people write it") << kTheirs;
    QTest::newRow("Windows line ends") << QByteArray(kTheirs).replace("\n", "\r\n");
    QTest::newRow("a mark of the byte order") << "\xEF\xBB\xBF" + kTheirs;
    QTest::newRow("tabs") << QByteArray(
        "{\n\t\"model\": \"opus\",\n\t\"a\": {\n\t\t\"b\": []\n\t}\n}");
    QTest::newRow("one line") << QByteArray(R"({"model":"opus","hooks":{"Stop":[]},"a":[1, 2]})");
    QTest::newRow("no hooks") << QByteArray("{\n    \"model\": \"opus\"\n}\n");
    QTest::newRow("empty") << QByteArray("{}");
    QTest::newRow("a hook for the same event")
        << QByteArray("{\n  \"hooks\": {\n    \"Stop\": [\n      { \"hooks\": [ { \"type\": "
                      "\"command\", \"command\": \"say done\" } ] }\n    ]\n  }\n}\n");
    QTest::newRow("brackets in texts")
        << QByteArray("{\n  \"a\": \"}],{\\\"\",\n  \"hooks\": { \"Stop\" : [ ] }\n}\n");
}

// Every byte that was there stays, in its order, and taking ours out gives the same file again.
void ClaudeHooksTest::leavesTheRestAsItIs()
{
    QFETCH(QByteArray, text);
    write(text);
    AgentHooks hooks = this->hooks();
    const auto installed = hooks.install();
    QVERIFY2(installed.changed, qPrintable(installed.error));
    QCOMPARE(hooks.state(), State::Installed);
    const QByteArray with = read();
    QVERIFY(with != text);
    qsizetype kept = 0;
    for (const char c : with) {
        if (kept < text.size() && c == text[kept])
            ++kept;
    }
    QCOMPARE(kept, text.size());
    if (text.contains("\r\n"))
        QCOMPARE(with.count('\n'), with.count("\r\n"));
    if (!text.contains('\n'))
        QVERIFY(!with.contains('\n'));

    QVERIFY(hooks.uninstall().changed);
    // An empty list that was there before goes too, when it held only ours in between.
    QByteArray expected = text;
    expected.replace("\"hooks\":{\"Stop\":[]},", "")
        .replace(",\n  \"hooks\": { \"Stop\" : [ ] }", "");
    QCOMPARE(read(), expected);
}

void ClaudeHooksTest::changesNothingTheSecondTime()
{
    write(kTheirs);
    QVERIFY(hooks().install().changed);
    const QByteArray text = read();
    const auto again = hooks().install();
    QVERIFY(!again.changed);
    QVERIFY(again.error.isEmpty());
    QCOMPARE(read(), text);
    QCOMPARE(backups().size(), 1);

    // Someone else's layout of the same entries is as good.
    write(QJsonDocument::fromJson(text).toJson());
    QCOMPARE(hooks().state(), State::Installed);
    QVERIFY(!hooks().install().changed);

    write(kTheirs);
    QVERIFY(!hooks().uninstall().changed);
    QCOMPARE(read(), kTheirs);
}

void ClaudeHooksTest::makesABackup()
{
    write(kTheirs);
    const auto result = hooks().install();
    QVERIFY(result.changed);
    QCOMPARE(read(result.backup), kTheirs);
    QVERIFY(isPrivate(result.backup)); // settings can hold keys
    QCOMPARE(backups().size(), 1);
}

void ClaudeHooksTest::putsWrongOnesRight()
{
    // Moved, with a label, twice, for some tools only, and for an event that is not used.
    write(R"({
  "hooks": {
    "SessionStart": [{ "hooks": [{ "type": "command", "command": "/old/highraven-hook", "args": ["--account", "home"] }] }],
    "Stop": [
      { "hooks": [{ "type": "command", "command": "say done" }, { "type": "command", "command": "/old/highraven-hook" }] },
      { "hooks": [{ "type": "command", "command": "/old/highraven-hook" }] }
    ],
    "PostToolUse": [{ "matcher": "Bash", "hooks": [{ "type": "command", "command": "/old/highraven-hook" }] }],
    "PreToolUse": [{ "matcher": "*", "hooks": [{ "type": "command", "command": "/old/highraven-hook" }] }]
  }
})");
    QCOMPARE(hooks().state(), State::Outdated);
    QVERIFY(hooks().install().changed);
    QCOMPARE(hooks().state(), State::Installed);
    const QByteArray text = read();
    QVERIFY(!text.contains("/old/"));
    for (const QString &event : kEvents) {
        QCOMPARE(ours(text, event).size(), 1);
        QCOMPARE(ours(text, event).first().first, QString());
    }
    QVERIFY(!text.contains("PreToolUse"));
    QVERIFY(text.contains("say done"));

    // So is a label for the account, which older versions wrote.
    write(QByteArray(text).replace("\"claude\"", "\"claude\", \"--account\", \"work\""));
    QCOMPARE(hooks().state(), State::Outdated);
    QVERIFY(hooks().install().changed);
    QVERIFY(!read().contains("--account"));
    QCOMPARE(ours(read(), "Stop").size(), 1);
}

void ClaudeHooksTest::leavesATestCopyAlone()
{
    const QStringList test{"--data", "/tmp/test copy"};
    write(kTheirs);
    QVERIFY(hooks().install().changed);
    const QByteArray installed = read();
    QCOMPARE(hooks(test).state(), State::Absent);
    QVERIFY(hooks(test).install().changed);
    QCOMPARE(hooks().state(), State::Installed);
    QCOMPARE(hooks(test).state(), State::Installed);
    QCOMPARE(ours(read(), "Stop").size(), 2);
    QVERIFY(hooks(test).uninstall().changed);
    QCOMPARE(read(), installed);
    QVERIFY(hooks().uninstall().changed);
    QCOMPARE(read(), kTheirs);
}

// Written by hand, as one text for a shell.
void ClaudeHooksTest::readsTheOtherForm()
{
    write(
        R"({"hooks":{"Stop":[{"hooks":[{"type":"command","command":"\"C:\\High Raven\\highraven-hook.exe\" --account home"}]}]}})");
    QCOMPARE(hooks().state(), State::Outdated);
    QVERIFY(hooks().install().changed);
    QCOMPARE(ours(read(), "Stop").size(), 1);
    // A program that only has a similar name, or is given ours, is not ours.
    write(
        R"({"hooks":{"Stop":[{"hooks":[{"type":"command","command":"my-highraven-hook"},{"type":"command","command":"log /x/highraven-hook"}]}]}})");
    QCOMPARE(hooks().state(), State::Absent);
}

void ClaudeHooksTest::takesOnlyOursOut()
{
    write(R"({
  "hooks": {
    "Stop": [
      { "hooks": [ { "type": "command", "command": "/x/highraven-hook" }, { "type": "command", "command": "say done" } ] }
    ],
    "Notification": [ { "hooks": [ { "type": "command", "command": "/x/highraven-hook" } ] } ],
    "PreToolUse": []
  }
})");
    QVERIFY(hooks().uninstall().changed);
    QCOMPARE(read(), QByteArray(R"({
  "hooks": {
    "Stop": [
      { "hooks": [ { "type": "command", "command": "say done" } ] }
    ],
    "PreToolUse": []
  }
})"));
}

void ClaudeHooksTest::refusesWhatItCannotRead_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::newRow("not JSON") << QByteArray("{ \"model\": opus }");
    QTest::newRow("comments") << QByteArray("{\n  // mine\n  \"model\": \"opus\"\n}");
    QTest::newRow("a comma too many") << QByteArray("{\"a\":1,}");
    QTest::newRow("cut short") << kTheirs.first(200);
    QTest::newRow("a list") << QByteArray("[]");
    QTest::newRow("hooks is a list") << QByteArray("{\"hooks\":[]}");
    QTest::newRow("an event is an object") << QByteArray("{\"hooks\":{\"Stop\":{}}}");
    QTest::newRow("a group is a text") << QByteArray("{\"hooks\":{\"Stop\":[\"x\"]}}");
    QTest::newRow("a group's hooks") << QByteArray("{\"hooks\":{\"Stop\":[{\"hooks\":{}}]}}");
    QTest::newRow("hooks twice") << QByteArray("{\"hooks\":{},\"hooks\":{}}");
    QTest::newRow("an event twice") << QByteArray("{\"hooks\":{\"Stop\":[],\"Stop\":[]}}");
}

void ClaudeHooksTest::refusesWhatItCannotRead()
{
    QFETCH(QByteArray, text);
    write(text);
    QString error;
    QCOMPARE(hooks().state(&error), State::Unreadable);
    QVERIFY(!error.isEmpty());
    for (const auto &result : {hooks().install(), hooks().uninstall()}) {
        QVERIFY(!result.changed);
        QVERIFY(result.error.contains("settings.json was not changed: "));
    }
    QCOMPARE(read(), text);
    QCOMPARE(backups(), QStringList());
}

void ClaudeHooksTest::needsTheFolder()
{
    const QString missing = m_folder->filePath("missing");
    AgentHooks hooks(claudeHooks(), missing, {kHook, {}});
    QVERIFY(!hooks.install().error.isEmpty());
    QVERIFY(!QFile::exists(missing));
    QCOMPARE(hooks.state(), State::Absent);
}

void ClaudeHooksTest::followsALink()
{
#ifdef _WIN32
    QSKIP("links need a right there that few users have");
#else
    const QTemporaryDir elsewhere;
    const QString target = elsewhere.filePath("claude-settings.json");
    write(kTheirs);
    QVERIFY(QFile::rename(file(), target));
    QVERIFY(QFile::link(target, file()));
    const auto mode = QFile::permissions(target) | QFile::ReadGroup | QFile::ReadOther;
    QVERIFY(QFile::setPermissions(target, mode));
    QVERIFY(hooks().install().changed);
    QCOMPARE(QFile::permissions(target), mode);
    QVERIFY(QFileInfo(file()).isSymLink());
    QCOMPARE(hooks().state(), State::Installed);
    QVERIFY(read(target).contains("highraven-hook"));
#endif
}

// Claude Code saves a setting between our reading and our writing.
void ClaudeHooksTest::keepsWhatIsWrittenMeanwhile()
{
    write(kTheirs);
    AgentHooks hooks = this->hooks();
    static int calls;
    calls = 0;
    hooks.setBeforeWriting([](const QString &path) {
        if (++calls > 1)
            return;
        QFile settings(path);
        if (settings.open(QIODevice::WriteOnly))
            settings.write("{\n  \"model\": \"sonnet\"\n}\n");
    });
    const auto result = hooks.install();
    QVERIFY2(result.changed, qPrintable(result.error));
    QCOMPARE(calls, 2);
    QVERIFY(read().contains("\"model\": \"sonnet\""));
    QCOMPARE(hooks.state(), State::Installed);
    QCOMPARE(backups().size(), 1);
    QCOMPARE(read(result.backup), QByteArray("{\n  \"model\": \"sonnet\"\n}\n"));

    // Something that never stops writing.
    write(kTheirs);
    hooks.setBeforeWriting([](const QString &path) {
        QFile settings(path);
        if (settings.open(QIODevice::Append))
            settings.write("\n");
    });
    QVERIFY(hooks.install().error.contains("keeps writing"));
    QCOMPARE(hooks.state(), State::Absent);
}

QTEST_GUILESS_MAIN(ClaudeHooksTest)
#include "tst_claudehooks.moc"
