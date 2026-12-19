#include "collector/Collector.h"
#include "collector/CollectorConfig.h"
#include "collector/Machines.h"
#include "collector/PairingDesk.h"
#include "discovery/CollectorSeeker.h"
#include "platform/core/PrivateFiles.h"
#include "protocol/ProtocolVersion.h"
#include "secure/KeyStores.h"
#include "secure/LocalPairing.h"
#include "secure/OwnerClient.h"
#include "secure/TestTls.h"

#include <QDir>
#include <QSignalSpy>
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
    void keepsItsKey();
    void doesNotStartWithoutTheKeyThatMachinesKnow();
    void leavesNoKeyInTheKeyStore();
    void answersDiscoveryOnLoopback();

private:
    // On a free port, unless the test says another.
    void configure(const QByteArray &json = R"({"name": "Home", "port": 0})");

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
        Collector first(*m_paths);
        QCOMPARE(first.start(), InstanceLock::Result::Taken);
        Collector second(*m_paths);
        QCOMPARE(second.start(), InstanceLock::Result::AlreadyRunning);
    }
    Collector third(*m_paths);
    QCOMPARE(third.start(), InstanceLock::Result::Taken);
}

void CollectorTest::startsWithoutAConfig()
{
    QString error;
    const auto config = CollectorConfig::load(*m_paths, error);
    QVERIFY(config);
    QVERIFY(!config->name.isEmpty());
    QCOMPARE(config->listen, u"127.0.0.1"_s); // a test copy is nobody else's business
    QVERIFY(!config->port);
}

void CollectorTest::endsTheStreamsAndClosesTheDatabase()
{
    configure();
    QString error;
    std::unique_ptr<PinnedClient> client;
    bool isOpen = false;
    std::optional<PinnedAnswer> end;
    {
        Collector collector(*m_paths);
        QCOMPARE(collector.start(), InstanceLock::Result::Taken);
        client = ownerClient(m_paths->dataFolder(App::Collector), &error);
        QVERIFY2(client, qPrintable(error));
        QCOMPARE(client->port(), collector.port());
        client->setHeader(kProtocolHeader, "1");
        PinnedReply *stream = client->follow("/stream");
        connect(stream, &PinnedReply::received, this, [&isOpen] { isOpen = true; });
        connect(stream, &PinnedReply::finished, this,
                [&end](const PinnedAnswer &answer) { end = answer; });
        QTRY_VERIFY(isOpen);
    }
    QTRY_VERIFY(end);
    QCOMPARE(end->result, PinnedAnswer::Result::Answered);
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
    QTest::newRow("a name") << QByteArray(R"({"name": ""})") << u"\"name\""_s;
    QTest::newRow("an address") << QByteArray(R"({"listen": "home"})") << u"\"listen\""_s;
    QTest::newRow("a rule") << QByteArray(R"({"rules": {"stuck": 20}})") << u"\"stuck\""_s;
}

void CollectorTest::refusesAWrongConfig()
{
    QFETCH(const QByteArray, json);
    QFETCH(const QString, error);
    configure(json);
    {
        Collector collector(*m_paths);
        QCOMPARE(collector.start(), InstanceLock::Result::Failed);
        QVERIFY2(collector.errorString().contains(error), qPrintable(collector.errorString()));
        QVERIFY(collector.errorString().contains("config.json"_L1));
    }
    configure(); // and it can be mended
    Collector collector(*m_paths);
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
}

void CollectorTest::readsItsConfig()
{
    configure(R"({"name": " Home ", "listen": "*", "port": 1234, "rules": {"stuck": "5m"}})");
    QString error;
    const auto config = CollectorConfig::load(*m_paths, error);
    QVERIFY2(config, qPrintable(error));
    QCOMPARE(config->name, u"Home"_s);
    QVERIFY(config->listen.isEmpty());
    QCOMPARE(config->port, quint16(1234));
    QVERIFY(config->rules.stuck == std::chrono::minutes(5));
}

void CollectorTest::saysThatThePortIsTaken()
{
    QTcpServer other;
    QVERIFY(other.listen(QHostAddress::LocalHost, 0));
    configure(R"({"port": )" + QByteArray::number(other.serverPort()) + "}");
    Collector collector(*m_paths);
    QCOMPARE(collector.start(), InstanceLock::Result::Failed);
    QVERIFY2(collector.errorString().contains(QString::number(other.serverPort())),
             qPrintable(collector.errorString()));
}

void CollectorTest::keepsItsKey()
{
    configure();
    QList<Fingerprint> keys;
    QList<QByteArray> secrets;
    for (int i = 0; i < 2; ++i) {
        Collector collector(*m_paths);
        QCOMPARE(collector.start(), InstanceLock::Result::Taken);
        QString error;
        const auto local = LocalPairing::read(m_paths->dataFolder(App::Collector), &error);
        QVERIFY2(local, qPrintable(error));
        QCOMPARE(local->port, collector.port());
        keys.append(local->fingerprint);
        secrets.append(local->secret);
    }
    QCOMPARE(keys.at(0), keys.at(1));
    QVERIFY(secrets.at(0) != secrets.at(1));
}

void CollectorTest::doesNotStartWithoutTheKeyThatMachinesKnow()
{
    configure();
    {
        Collector collector(*m_paths);
        QCOMPARE(collector.start(), InstanceLock::Result::Taken);
        collector.machines().add({u"laptop"_s, TokenHash::of("r"), TokenHash::of("u"), false});
    }
    QVERIFY(QFile::remove(CollectorIdentity::fileIn(m_paths->dataFolder(App::Collector))));
    Collector collector(*m_paths);
    QCOMPARE(collector.start(), InstanceLock::Result::Failed);
    QVERIFY2(collector.errorString().contains("key"_L1), qPrintable(collector.errorString()));
}

// On Windows every connection leaves a copy there.
void CollectorTest::leavesNoKeyInTheKeyStore()
{
    configure();
    QString error;
    {
        Collector collector(*m_paths);
        QCOMPARE(collector.start(), InstanceLock::Result::Taken);
        const auto client = ownerClient(m_paths->dataFolder(App::Collector), &error);
        QCOMPARE(waitFor(client->send("GET", "/healthz")).status, 200);
    }
    const auto identity = CollectorIdentity::open(m_paths->dataFolder(App::Collector),
                                                  CollectorIdentity::WhenMissing::Refuse, &error);
    QVERIFY2(identity, qPrintable(error));
    const QStringList places = placesInKeyStores(*identity);
    QVERIFY2(places.isEmpty(), qPrintable(places.join(u", "_s)));
}

void CollectorTest::answersDiscoveryOnLoopback()
{
    configure();
    Collector collector(*m_paths);
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    const auto seek = [this] {
        CollectorSeeker seeker(m_paths->ports().discovery);
        seeker.setTargets(QHostAddress::LocalHost, {QHostAddress::LocalHost});
        seeker.setWait(std::chrono::milliseconds(300));
        QSignalSpy finished(&seeker, &CollectorSeeker::finished);
        seeker.start();
        return finished.wait() ? finished.first().first().value<QList<FoundCollector>>()
                               : QList<FoundCollector>();
    };
    QList<FoundCollector> found = seek();
    QCOMPARE(found.size(), 1);
    QCOMPARE(found.first().answer.port, collector.port());
    QCOMPARE(found.first().answer.name, u"Home"_s);
    QVERIFY(!found.first().answer.isOpenForPairing);
    collector.pairing().open();
    found = seek(); // from another port, so the limit of one answer a second is another's
    QCOMPARE(found.size(), 1);
    QVERIFY(found.first().answer.isOpenForPairing);
}

HIGHRAVEN_TLS_TEST_MAIN(CollectorTest)
#include "tst_collector.moc"
