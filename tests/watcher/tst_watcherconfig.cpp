#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "watcher/WatcherConfig.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

class WatcherConfigTest : public QObject
{
    Q_OBJECT

private slots:
    void withoutAFile();
    void everything();
    void mistakesShow_data();
    void mistakesShow();
    void changesOnlyWhatDiffers();
    void writesNothingWrong();

private:
    std::optional<WatcherConfig> load(const QByteArray &text);

    QString m_error;
};

std::optional<WatcherConfig> WatcherConfigTest::load(const QByteArray &text)
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    if (!text.isEmpty() && (!ensurePrivateFolder(paths.dataFolder(App::Watcher)) ||
                            !writePrivateFile(paths.configFile(App::Watcher), text)))
        qFatal("cannot write the config");
    m_error.clear();
    return WatcherConfig::load(paths, m_error);
}

void WatcherConfigTest::withoutAFile()
{
    const auto config = load({});
    QVERIFY(config);
    QVERIFY(!config->machine.isEmpty());
    QVERIFY(!config->summaries.automatic);
    QCOMPARE(config->summaries.interval, 15min);
    QVERIFY(!config->progress.automatic);
    QCOMPARE(config->progress.interval, 10min);
    QCOMPARE(config->heartbeat, 30s);
    QVERIFY(config->usage.read);
    QCOMPARE(config->usage.interval, 10min);
    QVERIFY(config->sendLoad);
    QVERIFY(!config->ecapplog.enabled);
}

void WatcherConfigTest::everything()
{
    const auto config = load(R"({
        "machine": "laptop",
        "heartbeat_seconds": 0,
        "summaries": {"automatic": true, "interval_minutes": 5, "model": "small",
                      "claude": "/opt/claude", "prompts": 3},
        "progress": {"automatic": true, "interval_minutes": 7},
        "usage": {"read": false, "interval_minutes": 60},
        "send_load": false,
        "ecapplog": "127.0.0.1:14200",
        "from_the_future": 1})");
    QVERIFY2(config, qPrintable(m_error));
    QCOMPARE(config->machine, u"laptop"_s);
    QCOMPARE(config->heartbeat, 0s);
    QVERIFY(config->summaries.automatic);
    QCOMPARE(config->summaries.interval, 5min);
    QCOMPARE(config->summaries.model, u"small"_s);
    QCOMPARE(config->summaries.claude, u"/opt/claude"_s);
    QCOMPARE(config->summaries.prompts, 3);
    QVERIFY(config->progress.automatic);
    QCOMPARE(config->progress.interval, 7min);
    QVERIFY(!config->usage.read);
    QCOMPARE(config->usage.interval, 60min);
    QVERIFY(!config->sendLoad);
    QVERIFY(config->ecapplog.enabled);
    QCOMPARE(config->ecapplog.port, quint16(14200));
}

void WatcherConfigTest::mistakesShow_data()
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
    QTest::newRow("progress") << QByteArray(R"({"progress": {"automatic": 1}})") << u"progress"_s;
    QTest::newRow("progress all the time")
        << QByteArray(R"({"progress": {"interval_minutes": 0}})") << u"progress"_s;
    QTest::newRow("read") << QByteArray(R"({"usage": {"read": 1}})") << u"\"read\""_s;
    QTest::newRow("too often") << QByteArray(R"({"usage": {"interval_minutes": 4}})")
                               << u"from 5 to 60"_s;
    QTest::newRow("too seldom") << QByteArray(R"({"usage": {"interval_minutes": 61}})")
                                << u"from 5 to 60"_s;
    QTest::newRow("load") << QByteArray(R"({"send_load": "no"})") << u"send_load"_s;
    QTest::newRow("ecapplog") << QByteArray(R"({"ecapplog": 123})") << u"ecapplog"_s;
}

void WatcherConfigTest::mistakesShow()
{
    QFETCH(QByteArray, text);
    QFETCH(QString, says);
    QVERIFY(!load(text));
    QVERIFY2(m_error.contains(says), qPrintable(m_error));
    QVERIFY(m_error.contains("config.json"_L1));
}

void WatcherConfigTest::changesOnlyWhatDiffers()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    const QString file = paths.configFile(App::Watcher);
    const auto content = [&file] {
        QFile in(file);
        return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object()
                                            : QJsonObject();
    };
    QString error;
    const auto before = WatcherConfig::load(paths, error);
    QVERIFY(before);
    QVERIFY(WatcherConfig::change(paths, *before, *before, error));
    QVERIFY(!QFile::exists(file));

    // Edited by hand meanwhile.
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Watcher)));
    QVERIFY(writePrivateFile(file, R"({"from_the_future": 1, "heartbeat_seconds": 7,
        "summaries": {"prompts": 3, "later": true}})"));
    WatcherConfig after = *before;
    after.summaries.automatic = true;
    after.summaries.interval = 0min;
    after.usage.interval = 20min;
    after.sendLoad = false;
    QVERIFY2(WatcherConfig::change(paths, *before, after, error), qPrintable(error));
    const QJsonObject expected{{"from_the_future"_L1, 1},
                               {"heartbeat_seconds"_L1, 7},
                               {"summaries"_L1, QJsonObject{{"prompts"_L1, 3},
                                                            {"later"_L1, true},
                                                            {"automatic"_L1, true},
                                                            {"interval_minutes"_L1, 0}}},
                               {"usage"_L1, QJsonObject{{"interval_minutes"_L1, 20}}},
                               {"send_load"_L1, false}};
    QCOMPARE(content(), expected);
    QVERIFY(isPrivate(file));

    const auto now = WatcherConfig::load(paths, error);
    QVERIFY2(now, qPrintable(error));
    QCOMPARE(now->heartbeat, 7s);
    QCOMPARE(now->summaries.interval, 0min);
    QVERIFY(now->summaries.automatic);
    QVERIFY(now->usage.read);
    QCOMPARE(now->usage.interval, 20min);
    QVERIFY(!now->sendLoad);
}

void WatcherConfigTest::writesNothingWrong()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    const QString file = paths.configFile(App::Watcher);
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Watcher)));
    for (const QByteArray &text : {QByteArray("{"), QByteArray(R"({"heartbeat_seconds": "x"})")}) {
        QVERIFY(writePrivateFile(file, text));
        WatcherConfig after;
        after.summaries.automatic = true;
        QString error;
        QVERIFY(!WatcherConfig::change(paths, {}, after, error));
        QVERIFY2(error.contains("config.json"_L1), qPrintable(error));
        QFile in(file);
        QVERIFY(in.open(QIODevice::ReadOnly));
        QCOMPARE(in.readAll(), text);
    }
}

QTEST_GUILESS_MAIN(WatcherConfigTest)
#include "tst_watcherconfig.moc"
