#include "collector/Collector.h"
#include "collector/CollectorConfig.h"
#include "platform/core/PrivateFiles.h"

#include <QDir>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace highraven;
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

QTEST_GUILESS_MAIN(CollectorTest)
#include "tst_collector.moc"
