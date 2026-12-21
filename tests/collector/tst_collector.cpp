#include "Events.h"
#include "collector/Collector.h"
#include "collector/CollectorConfig.h"
#include "collector/Machines.h"
#include "collector/PairingDesk.h"
#include "discovery/CollectorSeeker.h"
#include "forge/FakeServer.h"
#include "platform/core/PrivateFiles.h"
#include "protocol/ProtocolVersion.h"
#include "secure/KeyStores.h"
#include "secure/LocalPairing.h"
#include "secure/OwnerClient.h"
#include "secure/TestTls.h"
#include "support/TestFolder.h"
#include "support/Wait.h"

#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>

#include <algorithm>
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
    void changesOnlyWhatDiffers();
    void guessesAWaitInTime();
    void saysThatThePortIsTaken();
    void keepsItsKey();
    void doesNotStartWithoutTheKeyThatMachinesKnow();
    void leavesNoKeyInTheKeyStore();
    void answersDiscoveryOnLoopback();
    void keepsASecondaryToThisComputer();
    void keepsItsConfigFromOthers();
    void stopsWhileAForgeDoesNotAnswer();
    void asksForgesForASecondaryOnlyWhileFollowed();

private:
    // On a free port, unless the test says another.
    void configure(const QByteArray &json = R"({"name": "Home", "port": 0})");

    std::unique_ptr<TestFolder> m_folder;
    std::unique_ptr<AppPaths> m_paths;
};

void CollectorTest::init()
{
    m_folder = std::make_unique<TestFolder>();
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
    QVERIFY(!config->name.isEmpty());
    QCOMPARE(config->listen, u"127.0.0.1"_s); // a test copy is nobody else's business
    QVERIFY(!config->port);
    QVERIFY(!config->ecapplog.enabled);
}

void CollectorTest::endsTheStreamsAndClosesTheDatabase()
{
    configure();
    QString error;
    std::unique_ptr<PinnedClient> client;
    bool isOpen = false;
    std::optional<PinnedAnswer> end;
    {
        Collector collector(*m_paths, {});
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
    QTest::newRow("ecapplog") << QByteArray(R"({"ecapplog": 42})") << u"\"ecapplog\""_s;
    QTest::newRow("a role") << QByteArray(R"({"role": "tertiary"})") << u"\"role\""_s;
    QTest::newRow("a secondary of nobody")
        << QByteArray(R"({"role": "secondary"})") << u"\"primary\""_s;
    QTest::newRow("a primary without a key")
        << QByteArray(R"({"role": "secondary", "primary": {"name": "Home", "fingerprint": "x"}})")
        << u"\"primary\""_s;
    QTest::newRow("a primary without a name")
        << QByteArray(R"({"role": "secondary", "primary": {"fingerprint": ")" +
                      QByteArray(64, 'a') + R"("}})")
        << u"\"primary\""_s;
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
    configure(R"({"name": " Home ", "listen": "*", "port": 1234, "rules": {"stuck": "5m"}})");
    QString error;
    const auto config = CollectorConfig::load(*m_paths, error);
    QVERIFY2(config, qPrintable(error));
    QCOMPARE(config->name, u"Home"_s);
    QVERIFY(config->listen.isEmpty());
    QCOMPARE(config->port, quint16(1234));
    QVERIFY(config->rules.stuck == std::chrono::minutes(5));
    QVERIFY(config->forges.entries().isEmpty());
    QVERIFY(!config->notices.ciFailed);

    configure(R"({"notify": {"ci_failed": true},
                  "forges": [{"host": "github.com", "kind": "github", "token": "SECRET"}],
                  "ecapplog": {"enabled": true, "address": "127.0.0.1", "port": 14100}})");
    const auto second = CollectorConfig::load(*m_paths, error);
    QVERIFY2(second, qPrintable(error));
    QVERIFY(second->notices.ciFailed);
    QCOMPARE(second->forges.choose(u"github.com/example/shop"_s), 0);
    QVERIFY(second->ecapplog.enabled);
    QCOMPARE(second->ecapplog.port, quint16(14100));
    QCOMPARE(second->role, CollectorConfig::Role::Primary); // with no role
    QVERIFY(!second->primary);

    const QByteArray key(64, 'a');
    configure(R"({"role": "secondary", "listen": "*",
                  "primary": {"name": "Home", "fingerprint": ")" +
              key + R"(", "copied_at": "2026-12-20T09:30:00Z"}})");
    const auto secondary = CollectorConfig::load(*m_paths, error);
    QVERIFY2(secondary, qPrintable(error));
    QVERIFY(secondary->isSecondary());
    QCOMPARE(secondary->primary->name, u"Home"_s);
    QCOMPARE(secondary->primary->fingerprint.toString(), QString::fromLatin1(key));
    QCOMPARE(secondary->primary->copiedAt, timeFromText(u"2026-12-20T09:30:00Z"));
    QVERIFY(secondary->listen.isEmpty());
    QCOMPARE(secondary->listensOn(), u"127.0.0.1"_s);
    configure(R"({"role": "off"})");
    QCOMPARE(CollectorConfig::load(*m_paths, error)->role, CollectorConfig::Role::Off);
}

void CollectorTest::changesOnlyWhatDiffers()
{
    const QByteArray forges = R"([{"host": "github.com", "kind": "github", "token": "SECRET"}])";
    configure(R"({"name": "Home", "rules": {"stale": "3h"}, "ntfy": {"token": "kept"},
                  "forges": )" +
              forges + "}");
    QString error;
    const auto before = CollectorConfig::load(*m_paths, error);
    QVERIFY2(before, qPrintable(error));
    QCOMPARE(before->ntfy.token, u"kept"_s); // turned off, not forgotten
    CollectorConfig after = *before;
    after.listen.clear();
    after.port = 4321;
    after.rules.stuck = std::chrono::seconds(5400);
    after.rules.keepEvents = std::chrono::days(60);
    after.notices.computers = NoticeRules::Computers::All;
    QVERIFY2(CollectorConfig::change(*m_paths, *before, after, error), qPrintable(error));
    QFile file(m_paths->configFile(App::Collector));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QJsonObject expected{
        {"name"_L1, "Home"_L1},
        {"listen"_L1, "*"_L1},
        {"port"_L1, 4321},
        {"rules"_L1,
         QJsonObject{{"stale"_L1, "3h"_L1}, {"stuck"_L1, "90m"_L1}, {"keep_events"_L1, "60d"_L1}}},
        {"notify"_L1, QJsonObject{{"computers"_L1, "all"_L1}}},
        {"ntfy"_L1, QJsonObject{{"token"_L1, "kept"_L1}}},
        {"forges"_L1, QJsonDocument::fromJson(forges).array()}};
    QCOMPARE(QJsonDocument::fromJson(file.readAll()).object(), expected);
    file.close();
    QVERIFY(isPrivate(file.fileName()));
    const auto now = CollectorConfig::load(*m_paths, error);
    QVERIFY2(now, qPrintable(error));
    QVERIFY(now->rules == after.rules && now->notices == after.notices);

    // Neither a wrong value nor one beside somebody else's mistake.
    after = *now;
    after.name.clear();
    QVERIFY(!CollectorConfig::change(*m_paths, *now, after, error));
    configure("{");
    after.name = u"Attic"_s;
    QVERIFY(!CollectorConfig::change(*m_paths, *now, after, error));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("{"));
}

// The ticks alone would take 15 s more.
void CollectorTest::guessesAWaitInTime()
{
    configure(R"({"name": "Home", "port": 0, "rules": {"silent_tool": "1s"}})");
    Collector collector(*m_paths, {});
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    QString error;
    const auto client = ownerClient(m_paths->dataFolder(App::Collector), &error);
    QVERIFY2(client, qPrintable(error));
    client->setHeader(kProtocolHeader, "1");
    QByteArray told;
    PinnedReply *stream = client->follow("/stream");
    connect(stream, &PinnedReply::received, this,
            [&told](const QByteArray &data) { told += data; });
    QTRY_VERIFY(told.contains("reset"));
    Script s(u"s1"_s);
    const Time now =
        std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    std::optional<PinnedAnswer> answer;
    connect(client->send("POST", "/events", {{"events"_L1, QJsonArray{s.call(now).toJson()}}}),
            &PinnedReply::finished, this, [&answer](const PinnedAnswer &got) { answer = got; });
    QTRY_VERIFY(answer);
    QCOMPARE(answer->status, 200);
    QTRY_VERIFY_WITH_TIMEOUT(told.contains("\"state\":\"needs_input\""), 10000);
    QVERIFY(told.contains("\"state_confidence\":\"inferred\""));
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

void CollectorTest::keepsItsKey()
{
    configure();
    QList<Fingerprint> keys;
    QList<QByteArray> secrets;
    for (int i = 0; i < 2; ++i) {
        Collector collector(*m_paths, Collector::Options());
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
        Collector collector(*m_paths, Collector::Options());
        QCOMPARE(collector.start(), InstanceLock::Result::Taken);
        collector.machines().add({u"laptop"_s, TokenHash::of("r"), TokenHash::of("u"), false});
    }
    QVERIFY(QFile::remove(CollectorIdentity::fileIn(m_paths->dataFolder(App::Collector))));
    Collector collector(*m_paths, Collector::Options());
    QCOMPARE(collector.start(), InstanceLock::Result::Failed);
    QVERIFY2(collector.errorString().contains("key"_L1), qPrintable(collector.errorString()));
}

// On Windows every connection leaves a copy there.
void CollectorTest::leavesNoKeyInTheKeyStore()
{
    configure();
    QString error;
    {
        Collector collector(*m_paths, Collector::Options());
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
    Collector collector(*m_paths, Collector::Options());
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

// docs/one-app.md, "Security": whatever "listen" says, until it takes other computers (M16).
void CollectorTest::keepsASecondaryToThisComputer()
{
    configure(R"({"name": "Laptop", "port": 0, "listen": "*", "role": "secondary",
                  "primary": {"name": "Home", "fingerprint": ")" +
              QByteArray(64, 'a') + R"("}})");
    Collector collector(*m_paths, Collector::Options());
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    QVERIFY(collector.status()["local_only"_L1].toBool());
    QVERIFY2(collector.place().startsWith("127.0.0.1"_L1), qPrintable(collector.place()));

    // Reporter and the UI beside it come over loopback, as ever.
    QString error;
    const auto client = ownerClient(m_paths->dataFolder(App::Collector), &error);
    QVERIFY2(client, qPrintable(error));
    client->setHeader(kProtocolHeader, "1");
    std::optional<PinnedAnswer> answer;
    connect(client->send("GET", "/settings"), &PinnedReply::finished, this,
            [&answer](const PinnedAnswer &got) { answer = got; });
    QTRY_VERIFY_WITH_TIMEOUT(answer, 30000);
    QCOMPARE(answer->status, 200);
    QCOMPARE(answer->json().value_or(QJsonObject())["role"_L1].toString(), u"secondary"_s);

    // Others find nothing there.
    const QList<QHostAddress> addresses = QNetworkInterface::allAddresses();
    const auto other = std::ranges::find_if(addresses, [](const QHostAddress &address) {
        return address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback() &&
               !address.isLinkLocal();
    });
    if (other == addresses.end())
        return;
    // macOS says a socket to its own address is connected even when it was refused, with no
    // peer: only a connection with one counts.
    const auto reaches = [&other](quint16 port) {
        QTcpSocket socket;
        socket.connectToHost(*other, port);
        const bool isConnected = socket.waitForConnected(5000) && socket.peerPort() == port &&
                                 !socket.peerAddress().isNull();
        qInfo("%s, port %d: %s", qPrintable(other->toString()), int(port),
              isConnected ? "connected" : qPrintable(socket.errorString()));
        return isConnected;
    };
    // What this computer does with a listener of loopback alone, and with a port where nothing
    // listens: a filter of the network on it may take every connection.
    QTcpServer here;
    QVERIFY(here.listen(QHostAddress::LocalHost, 0));
    QTcpServer gone;
    QVERIFY(gone.listen(QHostAddress::LocalHost, 0));
    const quint16 free = gone.serverPort();
    gone.close();
    const bool reachesFree = reaches(free);
    const bool reachesHere = reaches(here.serverPort());
    const bool reachesCollector = reaches(collector.port());
    QCOMPARE(reachesCollector, reachesHere);
    if (reachesFree) {
        qWarning("this computer connects to its own address where nothing listens there, so "
                 "this cannot tell");
    } else {
        QVERIFY(!reachesHere);
        QVERIFY(!reachesCollector);
    }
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
    configure(
        QJsonDocument(QJsonObject{{"port"_L1, 0}, {"forges"_L1, QJsonArray{entry}}}).toJson());
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"is plain HTTP"_s));
    auto collector = std::make_unique<Collector>(*m_paths, Collector::Options());
    QCOMPARE(collector->start(), InstanceLock::Result::Taken);

    const Time now =
        std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    Event event = Script(u"s1"_s).turn(now);
    event.repos =
        QList<Repo>{{u"."_s, u"github.com/example/shop"_s, u"main"_s, QString(40, u'a'), now}};
    QString error;
    const auto client = ownerClient(m_paths->dataFolder(App::Collector), &error);
    QVERIFY2(client, qPrintable(error));
    client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    QCOMPARE(waitFor(client->send("POST", "/events", {{"events"_L1, QJsonArray{event.toJson()}}}))
                 .status,
             200);

    QTRY_COMPARE_WITH_TIMEOUT(asked, 1, 30'000); // by its own clock
    QElapsedTimer taken;
    taken.start();
    collector.reset();
    QVERIFY2(taken.elapsed() < 5000, "stopping waited for the forge");
}

// docs/one-app.md, "When it works, and when it is quiet".
void CollectorTest::asksForgesForASecondaryOnlyWhileFollowed()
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
    configure(QJsonDocument(
                  QJsonObject{{"port"_L1, 0},
                              {"role"_L1, "secondary"_L1},
                              {"primary"_L1, QJsonObject{{"name"_L1, "Home"_L1},
                                                         {"fingerprint"_L1, QString(64, u'a')}}},
                              {"forges"_L1, QJsonArray{entry}}})
                  .toJson());
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"is plain HTTP"_s));
    Collector::Options options;
    options.forgeTick = std::chrono::minutes(10); // so that only following can make it ask
    Collector collector(*m_paths, std::move(options));
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    QCOMPARE(collector.status()["following"_L1].toInt(), 0);
    QVERIFY(!collector.status()["asks_forges"_L1].toBool());
    QTest::qWait(2500); // past the poller's first tick, to see that nothing happens
    QCOMPARE(asked, 0);

    QString error;
    const auto client = ownerClient(m_paths->dataFolder(App::Collector), &error);
    QVERIFY2(client, qPrintable(error));
    client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    PinnedReply *stream = client->follow("/stream");
    bool isOpen = false;
    connect(stream, &PinnedReply::received, this, [&isOpen] { isOpen = true; });
    QTRY_VERIFY_WITH_TIMEOUT(isOpen, 30'000);
    QCOMPARE(waitFor(client->send("PUT", "/following", {{"following"_L1, true}})).status, 204);
    QCOMPARE(collector.status()["following"_L1].toInt(), 1);
    QVERIFY(collector.status()["asks_forges"_L1].toBool());
    // At once, not at its next tick: the token is tested.
    QTRY_VERIFY_WITH_TIMEOUT(asked > 0, 60'000);

    // Its stream takes the following with it.
    stream->abort();
    QTRY_COMPARE_WITH_TIMEOUT(collector.status()["following"_L1].toInt(), 0, 30'000);
    QVERIFY(!collector.status()["asks_forges"_L1].toBool());
}

HIGHRAVEN_TLS_TEST_MAIN(CollectorTest)
#include "tst_collector.moc"
