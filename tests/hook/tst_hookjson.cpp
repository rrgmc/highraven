#include "hook/HandOver.h"
#include "hook/HookJson.h"
#include "hook/HookOptions.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

using namespace highraven;

namespace
{

QJsonObject parsed(const std::string &json)
{
    return QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
}

} // namespace

class HookJsonTest : public QObject
{
    Q_OBJECT

private slots:
    void writesStrings_data();
    void writesStrings();
    void takesOnlyObjects_data();
    void takesOnlyObjects();
    void readsFields_data();
    void readsFields();
    void writesTimes();
    void putsTheInputInUnchanged();
    void givesEachAgentsOwnVariables();
    void readsOptions();
    void takesOnlyTheStateOfAStatusLine();
};

void HookJsonTest::writesStrings_data()
{
    QTest::addColumn<QString>("text");
    QTest::newRow("empty") << QString();
    QTest::newRow("plain") << QStringLiteral("work");
    QTest::newRow("windows path") << QStringLiteral("C:\\Users\\me\\.agent");
    QTest::newRow("quotes") << QStringLiteral("say \"hi\"");
    QTest::newRow("control characters") << QStringLiteral("a\nb\tc\x01\x1f");
    QTest::newRow("beyond ASCII") << QString::fromUtf8("a\xc3\xa7\xc3\xa3o \xf0\x9f\x90\xa6");
}

void HookJsonTest::writesStrings()
{
    QFETCH(QString, text);
    QCOMPARE(parsed("{\"x\":" + jsonString(text.toStdString()) + "}")["x"].toString(), text);
}

void HookJsonTest::takesOnlyObjects_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::addColumn<QByteArray>("object");
    const auto same = [](const char *name, const char *text) {
        QTest::newRow(name) << QByteArray(text) << QByteArray(text);
    };
    const auto refused = [](const char *name, const char *text) {
        QTest::newRow(name) << QByteArray(text) << QByteArray();
    };
    same("empty object", "{}");
    same("nested", R"({"a":[1,{"b":[]}],"c":{"d":"}"}})");
    same("brackets in strings", R"({"a":"]}\"{[","b":"\\"})");
    QTest::newRow("space around") << QByteArray("\r\n {\"a\":1}\n") << QByteArray("{\"a\":1}");
    refused("nothing", "");
    refused("space", " \n");
    refused("a list", "[{}]");
    refused("a word", "null");
    refused("cut short", R"({"a":{"b":1})");
    refused("cut in a string", R"({"a":"b)");
    refused("cut after a backslash", R"({"a":"b\)");
    refused("two objects", "{}{}");
    refused("more fields after it", R"({"a":1},"id":"x")");
    refused("wrong bracket", R"({"a":[1}])");
}

void HookJsonTest::takesOnlyObjects()
{
    QFETCH(QByteArray, text);
    QFETCH(QByteArray, object);
    const std::string input = text.toStdString();
    QCOMPARE(QByteArray(std::string(jsonObject(input)).c_str()), object);
}

void HookJsonTest::readsFields_data()
{
    QTest::addColumn<QByteArray>("object");
    QTest::addColumn<QByteArray>("value"); // null for none
    QTest::newRow("number") << QByteArray(R"({"port":47612})") << QByteArray("47612");
    QTest::newRow("spaced, not first")
        << QByteArray("{\n  \"a\": \"x\",\n  \"port\" : 12 \n}") << QByteArray("12");
    QTest::newRow("string") << QByteArray(R"({"port":"a,b}"})") << QByteArray(R"("a,b}")");
    QTest::newRow("object") << QByteArray(R"({"port":{"a":[1,2]},"b":2})")
                            << QByteArray(R"({"a":[1,2]})");
    QTest::newRow("none") << QByteArray(R"({"ports":1})") << QByteArray();
    QTest::newRow("deeper") << QByteArray(R"({"a":{"port":1},"b":[{"port":2}]})") << QByteArray();
    QTest::newRow("as a value") << QByteArray(R"({"a":"port","b":1})") << QByteArray();
    QTest::newRow("no object") << QByteArray() << QByteArray();
}

void HookJsonTest::readsFields()
{
    QFETCH(QByteArray, object);
    QFETCH(QByteArray, value);
    const std::string text = object.toStdString();
    const auto found = jsonField(text, "port");
    QCOMPARE(found.has_value(), !value.isNull());
    QCOMPARE(std::string(found.value_or("")), value.toStdString());
}

void HookJsonTest::writesTimes()
{
    QCOMPARE(isoTime(0), std::string("1970-01-01T00:00:00.000000Z"));
    const QDateTime when(QDate(2028, 2, 29), QTime(23, 59, 58, 7), QTimeZone::UTC);
    const std::string text = isoTime(when.toMSecsSinceEpoch() * 1000 + 123);
    QCOMPARE(text, std::string("2028-02-29T23:59:58.007123Z"));
    QCOMPARE(QDateTime::fromString(QString::fromStdString(text), Qt::ISODateWithMs), when);
}

void HookJsonTest::putsTheInputInUnchanged()
{
    HookOptions options;
    options.agent = "claude";
    const std::string input = R"({"session_id":"s1","prompt":"x \"y\" }","n":12345678901234})";
    qputenv("CLAUDE_CONFIG_DIR", "C:\\Users\\me\\.claude-work");
    qputenv("CLAUDE_CODE_BRIDGE_SESSION_ID", "session_01AB");
    qputenv("CLAUDE_CODE_HOST_SESSION_ID", "local_1a-2b");
    qputenv("CLAUDE_CODE_USER_EMAIL", "someone@example.com");
    qputenv("CLAUDE_CODE_ORGANIZATION_UUID", "1a-2b");
    const std::string body = handOverBody(options, "0f", 1000000, {}, input);
    QVERIFY(body.ends_with(",\"input\":" + input + "}"));
    const QJsonObject object = parsed(body);
    QCOMPARE(object["id"].toString(), QStringLiteral("0f"));
    QCOMPARE(object["agent"].toString(), QStringLiteral("claude"));
    QVERIFY(!object.contains("account"));
    QCOMPARE(object["app_account"].toObject(),
             (QJsonObject{{"email", "someone@example.com"}, {"organization", "1a-2b"}}));
    QCOMPARE(object["config_dir"].toString(), QStringLiteral("C:\\Users\\me\\.claude-work"));
    QCOMPARE(object["remote_control"].toBool(), true);
    QCOMPARE(object["remote_session"].toString(), QStringLiteral("session_01AB"));
    QCOMPARE(object["app_session"].toString(), QStringLiteral("local_1a-2b"));
    QCOMPARE(object["input"].toObject()["session_id"].toString(), QStringLiteral("s1"));

    qunsetenv("CLAUDE_CONFIG_DIR");
    qunsetenv("CLAUDE_CODE_BRIDGE_SESSION_ID");
    qunsetenv("CLAUDE_CODE_HOST_SESSION_ID");
    qunsetenv("CLAUDE_CODE_USER_EMAIL");
    qunsetenv("CLAUDE_CODE_ORGANIZATION_UUID");
    const QJsonObject plain = parsed(handOverBody({}, "0f", 0, {}, "{}"));
    QVERIFY(!plain.contains("config_dir"));
    QVERIFY(!plain.contains("app_account"));
    QVERIFY(!plain.contains("remote_session"));
    QVERIFY(!plain.contains("app_session"));
    QCOMPARE(plain["remote_control"], QJsonValue(false));
}

// An agent can be started by another one, whose variables its hooks have too.
void HookJsonTest::givesEachAgentsOwnVariables()
{
    qputenv("CLAUDE_CONFIG_DIR", "/home/me/.claude-work");
    qputenv("CLAUDE_CODE_BRIDGE_SESSION_ID", "session_01AB");
    qputenv("CLAUDE_CODE_HOST_SESSION_ID", "local_1a-2b");
    qputenv("CLAUDE_CODE_USER_EMAIL", "someone@example.com");
    qputenv("CODEX_HOME", "/home/me/.codex-work");
    HookOptions options;
    options.agent = "codex";
    const QJsonObject codex = parsed(handOverBody(options, "0f", 0, {}, "{}"));
    options.agent = "claude";
    const QJsonObject claude = parsed(handOverBody(options, "0f", 0, {}, "{}"));
    qunsetenv("CODEX_HOME");
    options.agent = "codex";
    const QJsonObject usual = parsed(handOverBody(options, "0f", 0, {}, "{}"));
    qunsetenv("CLAUDE_CONFIG_DIR");
    qunsetenv("CLAUDE_CODE_BRIDGE_SESSION_ID");
    qunsetenv("CLAUDE_CODE_HOST_SESSION_ID");
    qunsetenv("CLAUDE_CODE_USER_EMAIL");
    QCOMPARE(codex["config_dir"].toString(), QStringLiteral("/home/me/.codex-work"));
    QVERIFY(!codex.contains("remote_session"));
    QVERIFY(!codex.contains("app_session"));
    QVERIFY(!codex.contains("app_account"));
    QCOMPARE(claude["config_dir"].toString(), QStringLiteral("/home/me/.claude-work"));
    QCOMPARE(claude["remote_session"].toString(), QStringLiteral("session_01AB"));
    QVERIFY(!usual.contains("config_dir"));
}

void HookJsonTest::readsOptions()
{
    const HookOptions options = HookOptions::parse(
        {"--agent", "claude", "--account", "my work", "--spool-first", "--data", "folder"});
    QCOMPARE(options.agent, std::string("claude"));
    QVERIFY(options.spoolFirst);
    QCOMPARE(options.dataFolder, std::string("folder"));
    QCOMPARE(HookOptions::parse({"--agent", "claude", "--account"}).agent, std::string("claude"));

    // A longer hand-over is for a test copy only, and still ends long before the hook does.
    constexpr std::int64_t ms = 1000;
    QCOMPARE(options.handOverTime(), 200 * ms);
    QCOMPARE(HookOptions::parse({"--hand-over-ms", "5000"}).handOverTime(), 200 * ms);
    QCOMPARE(HookOptions::parse({"--hand-over-ms", "5000", "--data", "folder"}).handOverTime(),
             5000 * ms);
    QCOMPARE(HookOptions::parse({"--data", "folder", "--hand-over-ms", "600000"}).handOverTime(),
             10000 * ms);
    QCOMPARE(HookOptions::parse({"--data", "folder", "--hand-over-ms", "x"}).handOverTime(),
             200 * ms);
}

void HookJsonTest::takesOnlyTheStateOfAStatusLine()
{
    const std::string all = R"({"email":"someone@example.com","cwd":"/a","conversation_id":"c1",)"
                            R"("agent_state":"tool_use","tool_confirmation_pending":true})";
    const QJsonObject state = parsed(statusLineInput(all));
    QCOMPARE(state, QJsonObject({{QStringLiteral("hookEventName"), QStringLiteral("StatusLine")},
                                 {QStringLiteral("conversationId"), QStringLiteral("c1")},
                                 {QStringLiteral("toolConfirmationPending"), true}}));
    // It is left out when nothing waits.
    const QJsonObject other = parsed(statusLineInput(R"({"conversation_id":"c1"})"));
    QCOMPARE(other[QStringLiteral("toolConfirmationPending")], QJsonValue(false));
    for (const char *none : {R"({})", R"({"conversation_id":""})", R"({"conversation_id":null})",
                             R"({"conversation_id":["x"]})"})
        QCOMPARE(statusLineInput(none), std::string());
    QVERIFY(HookOptions::parse({"--agent", "antigravity", "--status-line"}).statusLine);
}

QTEST_GUILESS_MAIN(HookJsonTest)
#include "tst_hookjson.moc"
