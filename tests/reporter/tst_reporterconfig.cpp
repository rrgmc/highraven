#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "reporter/ReporterConfig.h"

#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

class ReporterConfigTest : public QObject
{
    Q_OBJECT

private slots:
    void withoutAFile();
    void everything();
    void mistakesShow_data();
    void mistakesShow();
    void accounts();

private:
    std::optional<ReporterConfig> load(const QByteArray &text);

    QString m_error;
};

std::optional<ReporterConfig> ReporterConfigTest::load(const QByteArray &text)
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    if (!text.isEmpty() && (!ensurePrivateFolder(paths.dataFolder(App::Reporter)) ||
                            !writePrivateFile(paths.configFile(App::Reporter), text)))
        qFatal("cannot write the config");
    m_error.clear();
    return ReporterConfig::load(paths, m_error);
}

void ReporterConfigTest::withoutAFile()
{
    const auto config = load({});
    QVERIFY(config);
    QVERIFY(!config->machine.isEmpty());
    QVERIFY(config->collectors.isEmpty());
    QVERIFY(!config->summaries.automatic);
    QCOMPARE(config->summaries.interval, 15min);
    QCOMPARE(config->heartbeat, 30s);
}

void ReporterConfigTest::everything()
{
    const auto config = load(R"({
        "machine": "laptop",
        "collectors": [
            {"name": "home", "address": "http://127.0.0.1:47611", "token": " t1 "},
            {"name": "away-2", "address": "https://board.example/raven", "token": "t2"}],
        "accounts": {"/config/work": "work"},
        "heartbeat_seconds": 0,
        "summaries": {"automatic": true, "interval_minutes": 5, "model": "small",
                      "claude": "/opt/claude", "prompts": 3},
        "from_the_future": 1})");
    QVERIFY2(config || m_error.contains("accounts"_L1), qPrintable(m_error));
#ifndef Q_OS_WIN // where that is no whole path
    QCOMPARE(config->machine, u"laptop"_s);
    QCOMPARE(config->collectors.size(), 2);
    QCOMPARE(config->collectors[0].token, u"t1"_s);
    QCOMPARE(config->collectors[1].address, QUrl(u"https://board.example/raven"_s));
    QCOMPARE(config->heartbeat, 0s);
    QVERIFY(config->summaries.automatic);
    QCOMPARE(config->summaries.interval, 5min);
    QCOMPARE(config->summaries.model, u"small"_s);
    QCOMPARE(config->summaries.claude, u"/opt/claude"_s);
    QCOMPARE(config->summaries.prompts, 3);
#endif
}

void ReporterConfigTest::mistakesShow_data()
{
    QTest::addColumn<QByteArray>("text");
    QTest::addColumn<QString>("says");
    QTest::newRow("no JSON") << QByteArray("{") << u"character"_s;
    QTest::newRow("no object") << QByteArray("[]") << u"not a JSON object"_s;
    const auto collector = [](const char *inside) {
        return QByteArray(R"({"collectors": [{)") + inside + "}]}";
    };
    QTest::newRow("one collector, no list") << QByteArray(R"({"collectors": {}})") << u"list"_s;
    QTest::newRow("no name") << collector(R"("address": "http://127.0.0.1:1", "token": "t")")
                             << u"\"name\""_s;
    QTest::newRow("a name that leaves the folder")
        << collector(R"("name": "../x", "address": "http://127.0.0.1:1", "token": "t")")
        << u"\"name\""_s;
    QTest::newRow("no token") << collector(R"("name": "a", "address": "http://127.0.0.1:1")")
                              << u"\"token\""_s;
    QTest::newRow("no address") << collector(R"("name": "a", "token": "t")") << u"\"address\""_s;
    QTest::newRow("plain http to another machine")
        << collector(R"("name": "a", "address": "http://192.0.2.1:1", "token": "t")")
        << u"plain http"_s;
    QTest::newRow("twice") << QByteArray(R"({"collectors": [
        {"name": "a", "address": "http://127.0.0.1:1", "token": "t"},
        {"name": "a", "address": "http://127.0.0.1:2", "token": "t"}]})")
                           << u"two collectors"_s;
    QTest::newRow("heartbeat") << QByteArray(R"({"heartbeat_seconds": "30s"})") << u"heartbeat"_s;
    QTest::newRow("automatic") << QByteArray(R"({"summaries": {"automatic": "yes"}})")
                               << u"automatic"_s;
    QTest::newRow("interval") << QByteArray(R"({"summaries": {"interval_minutes": -1}})")
                              << u"interval"_s;
    QTest::newRow("part of a path")
        << QByteArray(R"({"accounts": {"work": "work"}})") << u"accounts"_s;
}

void ReporterConfigTest::mistakesShow()
{
    QFETCH(QByteArray, text);
    QFETCH(QString, says);
    QVERIFY(!load(text));
    QVERIFY2(m_error.contains(says), qPrintable(m_error));
    QVERIFY(m_error.contains("config.json"_L1));
}

void ReporterConfigTest::accounts()
{
    ReporterConfig config;
    config.accounts = {{u"/config/work"_s, u"work"_s}, {u"/config/home"_s, u"home"_s}};
    QCOMPARE(config.accountOf(u"/config/home"_s, {}), u"home"_s);
    QCOMPARE(config.accountOf({}, u"/config/work/projects/a.jsonl"_s), u"work"_s);
    // Where the transcript is says more than a variable.
    QCOMPARE(config.accountOf(u"/config/home"_s, u"/config/work/projects/a.jsonl"_s), u"work"_s);
    QCOMPARE(config.accountOf(u"/config/workshop"_s, {}), QString());
    QCOMPARE(config.accountOf({}, {}), QString());
}

QTEST_GUILESS_MAIN(ReporterConfigTest)
#include "tst_reporterconfig.moc"
