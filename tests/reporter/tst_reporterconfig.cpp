#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "reporter/ReporterConfig.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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
    void changesOnlyWhatDiffers();
    void writesNothingWrong();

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
    QVERIFY(!config->summaries.automatic);
    QCOMPARE(config->summaries.interval, 15min);
    QCOMPARE(config->heartbeat, 30s);
}

void ReporterConfigTest::everything()
{
    const auto config = load(R"({
        "machine": "laptop",
        "accounts": {"/config/work": "work"},
        "heartbeat_seconds": 0,
        "summaries": {"automatic": true, "interval_minutes": 5, "model": "small",
                      "claude": "/opt/claude", "prompts": 3},
        "from_the_future": 1})");
    QVERIFY2(config || m_error.contains("accounts"_L1), qPrintable(m_error));
#ifndef Q_OS_WIN // where that is no whole path
    QCOMPARE(config->machine, u"laptop"_s);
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

void ReporterConfigTest::changesOnlyWhatDiffers()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    const QString file = paths.configFile(App::Reporter);
    const auto content = [&file] {
        QFile in(file);
        return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object()
                                            : QJsonObject();
    };
    QString error;
    const auto before = ReporterConfig::load(paths, error);
    QVERIFY(before);
    QVERIFY(ReporterConfig::change(paths, *before, *before, error));
    QVERIFY(!QFile::exists(file));

    // Edited by hand meanwhile.
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Reporter)));
    QVERIFY(writePrivateFile(file, R"({"from_the_future": 1, "heartbeat_seconds": 7,
        "notifications": {"machines": ["laptop"]},
        "summaries": {"prompts": 3, "later": true}})"));
    ReporterConfig after = *before;
    after.summaries.automatic = true;
    after.summaries.interval = 0min;
    QVERIFY2(ReporterConfig::change(paths, *before, after, error), qPrintable(error));
    const QJsonObject expected{
        {"from_the_future"_L1, 1},
        {"heartbeat_seconds"_L1, 7},
        // For the UI, which takes it over from versions up to 0.3.
        {"notifications"_L1, QJsonObject{{"machines"_L1, QJsonArray{u"laptop"_s}}}},
        {"summaries"_L1, QJsonObject{{"prompts"_L1, 3},
                                     {"later"_L1, true},
                                     {"automatic"_L1, true},
                                     {"interval_minutes"_L1, 0}}}};
    QCOMPARE(content(), expected);
    QVERIFY(isPrivate(file));

    const auto now = ReporterConfig::load(paths, error);
    QVERIFY2(now, qPrintable(error));
    QCOMPARE(now->heartbeat, 7s);
    QCOMPARE(now->summaries.interval, 0min);
    QVERIFY(now->summaries.automatic);
}

void ReporterConfigTest::writesNothingWrong()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    const QString file = paths.configFile(App::Reporter);
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Reporter)));
    for (const QByteArray &text : {QByteArray("{"), QByteArray(R"({"heartbeat_seconds": "x"})")}) {
        QVERIFY(writePrivateFile(file, text));
        ReporterConfig after;
        after.summaries.automatic = true;
        QString error;
        QVERIFY(!ReporterConfig::change(paths, {}, after, error));
        QVERIFY2(error.contains("config.json"_L1), qPrintable(error));
        QFile in(file);
        QVERIFY(in.open(QIODevice::ReadOnly));
        QCOMPARE(in.readAll(), text);
    }
}

QTEST_GUILESS_MAIN(ReporterConfigTest)
#include "tst_reporterconfig.moc"
