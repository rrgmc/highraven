#include "Events.h"
#include "collector/Collector.h"
#include "collector/CollectorConfig.h"
#include "forge/FakeServer.h"
#include "platform/core/PrivateFiles.h"

#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

class CollectorTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void oneForEachFolder();
    void startsWithoutAConfig();
    void endsTheStreamsAndClosesTheDatabase();
    void refusesAWrongConfig_data();
    void refusesAWrongConfig();
    void readsItsConfig();
    void saysThatThePortIsTaken();
    void keepsItsConfigFromOthers();
    void stopsWhileAForgeDoesNotAnswer();

private:
    // On a free port, unless the test says another.
    void configure(const QByteArray &json = R"({"token": "a-token-for-tests", "port": 0})");

    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<AppPaths> m_paths;
};

void CollectorTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
    m_paths = std::make_unique<AppPaths>(m_folder->path());
}

void CollectorTest::configure(const QByteArray &json)
{
    QVERIFY(QDir().mkpath(m_paths->dataFolder(App::Collector)));
    QFile file(m_paths->configFile(App::Collector));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(json);
}

void CollectorTest::oneForEachFolder()
{
    configure();
    {
        Collector first(*m_paths, {});
        QCOMPARE(first.start(), InstanceLock::Result::Taken);
        Collector second(*m_paths, {});
        QCOMPARE(second.start(), InstanceLock::Result::AlreadyRunning);
    }
    Collector third(*m_paths, {});
    QCOMPARE(third.start(), InstanceLock::Result::Taken);
}

void CollectorTest::startsWithoutAConfig()
{
    QString error;
    const auto config = CollectorConfig::load(*m_paths, error);
    QVERIFY(config);
    QVERIFY(config->token.isEmpty());
    QVERIFY(!config->port);
}

void CollectorTest::endsTheStreamsAndClosesTheDatabase()
{
    configure();
    QNetworkAccessManager network;
    network.setProxy(QNetworkProxy::NoProxy);
    std::unique_ptr<QNetworkReply> stream;
    {
        Collector collector(*m_paths, {});
        QCOMPARE(collector.start(), InstanceLock::Result::Taken);
        QNetworkRequest request(QUrl(collector.address() + u"/stream"_s));
        request.setRawHeader("Authorization", "Bearer a-token-for-tests");
        request.setRawHeader("Highraven-Protocol", "1");
        stream.reset(network.get(request));
        QTRY_VERIFY(stream->bytesAvailable() > 0);
    }
    QTRY_VERIFY(stream->isFinished());
    QCOMPARE(stream->error(), QNetworkReply::NoError);
    const QStringList files = QDir(m_paths->dataFolder(App::Collector)).entryList(QDir::Files);
    QVERIFY2(files.contains("collector.db"_L1), qPrintable(files.join(u' ')));
    QVERIFY(isPrivate(QDir(m_paths->dataFolder(App::Collector)).filePath(u"collector.db"_s)));
    QVERIFY2(files.filter(u"-wal"_s).isEmpty(), qPrintable(files.join(u' ')));
}

void CollectorTest::refusesAWrongConfig_data()
{
    QTest::addColumn<QByteArray>("json");
    QTest::addColumn<QString>("error");
    QTest::newRow("not json") << QByteArray("{token") << u"at character"_s;
    QTest::newRow("a list") << QByteArray("[]") << u"not a JSON object"_s;
    QTest::newRow("a port") << QByteArray(R"({"port": 70000})") << u"\"port\""_s;
    QTest::newRow("a kind of notice") << QByteArray(R"({"notify": {"ci": true}})") << u"\"ci\""_s;
    QTest::newRow("a forge") << QByteArray(
                                    R"({"forges": [{"host": "github.com", "token": "SECRET"}]})")
                             << u"entry 1"_s;
    QTest::newRow("two fallbacks")
        << QByteArray(
               R"({"forges": [{"host": "github.com", "kind": "github", "token": "SECRET"},
                       {"host": "github.com", "kind": "github", "token": "SECRET"}]})")
        << u"entries 1 and 2"_s;
    QTest::newRow("a rule") << QByteArray(R"({"rules": {"stuck": 20}})") << u"\"stuck\""_s;
}

void CollectorTest::refusesAWrongConfig()
{
    QFETCH(const QByteArray, json);
    QFETCH(const QString, error);
    configure(json);
    {
        Collector collector(*m_paths, {});
        QCOMPARE(collector.start(), InstanceLock::Result::Failed);
        QVERIFY2(collector.errorString().contains(error), qPrintable(collector.errorString()));
        QVERIFY(collector.errorString().contains("config.json"_L1));
        QVERIFY(!collector.errorString().contains("SECRET"_L1));
    }
    configure(); // and it can be mended
    Collector collector(*m_paths, {});
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
}

void CollectorTest::readsItsConfig()
{
    configure(R"({"token": " a ", "port": 1234, "rules": {"stuck": "5m"}})");
    QString error;
    const auto config = CollectorConfig::load(*m_paths, error);
    QVERIFY2(config, qPrintable(error));
    QCOMPARE(config->token, u"a"_s);
    QCOMPARE(config->port, quint16(1234));
    QVERIFY(config->rules.stuck == std::chrono::minutes(5));
    QVERIFY(config->forges.entries().isEmpty());
    QVERIFY(!config->notices.ciFailed);

    configure(R"({"notify": {"ci_failed": true},
                  "forges": [{"host": "github.com", "kind": "github", "token": "SECRET"}]})");
    const auto second = CollectorConfig::load(*m_paths, error);
    QVERIFY2(second, qPrintable(error));
    QVERIFY(second->notices.ciFailed);
    QCOMPARE(second->forges.choose(u"github.com/example/shop"_s), 0);
}

void CollectorTest::saysThatThePortIsTaken()
{
    QTcpServer other;
    QVERIFY(other.listen(QHostAddress::LocalHost, 0));
    configure(R"({"port": )" + QByteArray::number(other.serverPort()) + "}");
    Collector collector(*m_paths, {});
    QCOMPARE(collector.start(), InstanceLock::Result::Failed);
    QVERIFY2(collector.errorString().contains(QString::number(other.serverPort())),
             qPrintable(collector.errorString()));
}

void CollectorTest::keepsItsConfigFromOthers()
{
    configure(R"({"forges": [{"host": "github.com", "kind": "github", "token": "SECRET"}]})");
    QString error;
    QVERIFY2(CollectorConfig::load(*m_paths, error), qPrintable(error));
    QVERIFY(isPrivate(m_paths->configFile(App::Collector)));
}

void CollectorTest::stopsWhileAForgeDoesNotAnswer()
{
    int asked = 0;
    FakeServer forge([&asked](const FakeRequest &) {
        ++asked;
        return FakeReply{200, {}, {}, FakeReply::Way::Nothing};
    });
    const QJsonObject entry{{"host"_L1, "github.com"_L1},
                            {"kind"_L1, "github"_L1},
                            {"api"_L1, forge.address()},
                            {"token"_L1, "SECRET"_L1}};
    configure(QJsonDocument(QJsonObject{{"token"_L1, "a-token-for-tests"_L1},
                                        {"port"_L1, 0},
                                        {"forges"_L1, QJsonArray{entry}}})
                  .toJson());
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"is plain HTTP"_s));
    auto collector = std::make_unique<Collector>(*m_paths, Collector::Options());
    QCOMPARE(collector->start(), InstanceLock::Result::Taken);

    const Time now =
        std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    Event event = Script(u"s1"_s).turn(now);
    event.repos =
        QList<Repo>{{u"."_s, u"github.com/example/shop"_s, u"main"_s, QString(40, u'a'), now}};
    QNetworkAccessManager network;
    network.setProxy(QNetworkProxy::NoProxy);
    QNetworkRequest request(QUrl(collector->address() + u"/events"_s));
    request.setRawHeader("Authorization", "Bearer a-token-for-tests");
    request.setRawHeader("Highraven-Protocol", "1");
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const std::unique_ptr<QNetworkReply> reply(network.post(
        request, QJsonDocument(QJsonObject{{"events"_L1, QJsonArray{event.toJson()}}}).toJson()));
    QTRY_VERIFY(reply->isFinished());
    QCOMPARE(reply->error(), QNetworkReply::NoError);

    QTRY_COMPARE_WITH_TIMEOUT(asked, 1, 30'000); // by its own clock
    QElapsedTimer taken;
    taken.start();
    collector.reset();
    QVERIFY2(taken.elapsed() < 5000, "stopping waited for the forge");
}

QTEST_GUILESS_MAIN(CollectorTest)
#include "tst_collector.moc"
