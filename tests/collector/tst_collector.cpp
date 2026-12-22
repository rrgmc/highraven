#include "Events.h"
#include "collector/Board.h"
#include "collector/Collector.h"
#include "collector/CollectorConfig.h"
#include "collector/Machines.h"
#include "collector/PairingDesk.h"
#include "discovery/CollectorSeeker.h"
#include "discovery/DiscoveryScope.h"
#include "forge/FakeServer.h"
#include "platform/core/PrivateFiles.h"
#include "protocol/ProtocolVersion.h"
#include "secure/KeyStores.h"
#include "secure/LocalPairing.h"
#include "secure/OwnerClient.h"
#include "secure/PinnedClient.h"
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
#include <optional>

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
    void warnsOfWhatItDoesNotKnow();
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
    void asksForgesWhileAnyComputerFollows();
    void letsASecondaryTakeOtherComputers();
    void countsTheComputersThatReport();
    void findsASecondaryOnTheNetwork();
    void sendsToNtfyOnlyWhenAway();
    void sendsToNtfyWhatARestartLeftUndecided();
    void sendsToNtfyAtOnceUnlessToldOtherwise();
    void linksForNtfyOnlyWhileAViewerIsPaired();

private:
    // That of a secondary of "Home", listening on `listen` when it takes other computers.
    void configureSecondary(const QByteArray &listen, bool takesOthers);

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

void CollectorTest::configureSecondary(const QByteArray &listen, bool takesOthers)
{
    configure(R"({"name": "Laptop", "port": 0, "role": "secondary", "listen": ")" + listen +
              R"(", "other_computers": )" + (takesOthers ? "true" : "false") +
              R"(, "primary": {"name": "Home", "fingerprint": ")" + QByteArray(64, 'a') + R"("}})");
}

namespace
{

// Whether a plain connection to that address and port is taken. macOS says a socket to its own
// address is connected even when it was refused, with no peer: only a connection with one counts.
bool reaches(const QHostAddress &address, quint16 port)
{
    QTcpSocket socket;
    socket.connectToHost(address, port);
    const bool isConnected = socket.waitForConnected(5000) && socket.peerPort() == port &&
                             !socket.peerAddress().isNull();
    qInfo("%s, port %d: %s", qPrintable(address.toString()), int(port),
          isConnected ? "connected" : qPrintable(socket.errorString()));
    return isConnected;
}

// What the collector in `folder` answers there, to that token.
PinnedAnswer askAt(const QString &folder, const QHostAddress &address, const QByteArray &token,
                   const QByteArray &path)
{
    QString error;
    const auto local = LocalPairing::read(folder, &error);
    if (!local)
        qFatal("no pairing.json: %s", qPrintable(error));
    PinnedClient client(local->fingerprint);
    client.setAddress(address.toString(), local->port);
    client.setToken(token);
    client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    return waitFor(client.send("GET", path));
}

// A plain IPv4 address of this computer, which other computers could reach it at.
std::optional<QHostAddress> networkAddress()
{
    const QList<QHostAddress> addresses = QNetworkInterface::allAddresses();
    const auto other = std::ranges::find_if(addresses, [](const QHostAddress &address) {
        return address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback() &&
               !address.isLinkLocal();
    });
    return other == addresses.end() ? std::nullopt : std::optional(*other);
}

// What answers discovery on this computer.
QList<FoundCollector> seekHere(const AppPaths &paths)
{
    CollectorSeeker seeker(paths.ports().discovery);
    seeker.setTargets(QHostAddress::LocalHost, {QHostAddress::LocalHost});
    seeker.setWait(std::chrono::milliseconds(300));
    QSignalSpy finished(&seeker, &CollectorSeeker::finished);
    seeker.start();
    return waitForSignal(finished) ? finished.first().first().value<QList<FoundCollector>>()
                                   : QList<FoundCollector>();
}

} // namespace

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
        // SQLite makes them like the database.
        for (const auto suffix : {""_L1, "-wal"_L1, "-shm"_L1})
            QVERIFY2(
                isPrivate(
                    QDir(m_paths->dataFolder(App::Collector)).filePath("collector.db"_L1 + suffix)),
                suffix.data());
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
    QTest::newRow("rules in a list") << QByteArray(R"({"rules": ["20m"]})") << u"\"rules\""_s;
    QTest::newRow("phones that nobody can tell about")
        << QByteArray(R"({"notify": {"phones": "away", "computers": "all"}})")
        << u"only with \"in_use\""_s;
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

// A typo or a file of a newer version does not stop it.
void CollectorTest::warnsOfWhatItDoesNotKnow()
{
    configure(R"({"Listen": "localhost", "ntfi": {"token": "SECRET"}, "colour_of_the_sky": "blue",
                  "rules": {"stuk": "5m", "stale": "3h"}, "notify": {"ci_faild": true}})");
    const auto expect = [](const char *text) { QTest::ignoreMessage(QtWarningMsg, text); };
    expect(R"(config.json has an unknown "Listen", which is not used: is it "listen"?)");
    expect(R"(config.json has an unknown "ntfi", which is not used: is it "ntfy"?)");
    expect(R"(config.json has an unknown "colour_of_the_sky", which is not used)");
    expect(R"("rules" in config.json has an unknown "stuk", which is not used: is it "stuck"?)");
    expect(
        R"("notify" in config.json has an unknown "ci_faild", which is not used: is it "ci_failed"?)");
    Collector collector(*m_paths, {});
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    QString error;
    QCOMPARE(CollectorConfig::load(*m_paths, error)->rules.stale, std::chrono::hours(3));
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
    QVERIFY(second->notices.phones == NoticeRules::Phones::Always);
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
        return waitForSignal(finished) ? finished.first().first().value<QList<FoundCollector>>()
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

    // Watcher and the UI beside it come over loopback, as ever.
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
    const auto other = networkAddress();
    if (!other)
        return;
    // What this computer does with a listener of loopback alone, and with a port where nothing
    // listens: a filter of the network on it may take every connection.
    QTcpServer here;
    QVERIFY(here.listen(QHostAddress::LocalHost, 0));
    QTcpServer gone;
    QVERIFY(gone.listen(QHostAddress::LocalHost, 0));
    const quint16 free = gone.serverPort();
    gone.close();
    const bool reachesFree = reaches(*other, free);
    const bool reachesHere = reaches(*other, here.serverPort());
    const bool reachesCollector = reaches(*other, collector.port());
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
    // The token of ntfy too, also while it is turned off.
    for (const char *json :
         {R"({"forges": [{"host": "github.com", "kind": "github", "token": "SECRET"}]})",
          R"({"ntfy": {"address": "", "token": "SECRET"}})"}) {
        QFile::remove(m_paths->configFile(App::Collector));
        configure(json);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"was open to others"_s));
        QString error;
        QVERIFY2(CollectorConfig::load(*m_paths, error), qPrintable(error));
        QVERIFY(isPrivate(m_paths->configFile(App::Collector)));
    }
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

// docs/one-app.md, "A secondary for other computers": it works while any of the computers that
// report to it follows it, its own or another, and stops when the last one leaves.
void CollectorTest::asksForgesWhileAnyComputerFollows()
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
                  QJsonObject{{"name"_L1, "Laptop"_L1},
                              {"port"_L1, 0},
                              {"listen"_L1, "127.0.0.1"_L1},
                              {"role"_L1, "secondary"_L1},
                              {"other_computers"_L1, true},
                              {"primary"_L1, QJsonObject{{"name"_L1, "Home"_L1},
                                                         {"fingerprint"_L1, QString(64, u'a')}}},
                              {"forges"_L1, QJsonArray{entry}}})
                  .toJson());
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"is plain HTTP"_s));
    Collector::Options options;
    options.forgeTick = std::chrono::minutes(10); // so that only following can make it ask
    Collector collector(*m_paths, std::move(options));
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    QVERIFY(!collector.status()["asks_forges"_L1].toBool());
    collector.machines().add(
        {u"this"_s, TokenHash::of("hrr_this"), TokenHash::of("hru_this"), true});
    collector.machines().add(
        {u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false});

    // A UI with its stream open, as it follows the collector it shows.
    QString error;
    const auto local = LocalPairing::read(m_paths->dataFolder(App::Collector), &error);
    QVERIFY2(local, qPrintable(error));
    struct Follower {
        std::unique_ptr<PinnedClient> client;
        PinnedReply *stream = nullptr;
        bool isOpen = false;
    };
    const auto open = [&local](const QByteArray &token) {
        auto follower = std::make_unique<Follower>();
        follower->client = std::make_unique<PinnedClient>(local->fingerprint);
        follower->client->setAddress(u"127.0.0.1"_s, local->port);
        follower->client->setToken(token);
        follower->client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
        follower->stream = follower->client->follow("/stream");
        Follower *one = follower.get();
        QObject::connect(follower->stream, &PinnedReply::received, follower->client.get(),
                         [one] { one->isOpen = true; });
        return follower;
    };
    const auto setFollowing = [](Follower &follower, bool on) {
        return waitFor(follower.client->send("PUT", "/following", {{"following"_L1, on}})).status;
    };
    const auto following = [&collector] { return collector.status()["following"_L1].toInt(); };
    const auto asks = [&collector] { return collector.status()["asks_forges"_L1].toBool(); };

    // Another computer first, while its own may follow the primary.
    const auto desk = open("hru_desk");
    QTRY_VERIFY_WITH_TIMEOUT(desk->isOpen, 30'000);
    QCOMPARE(setFollowing(*desk, true), 204);
    QCOMPARE(following(), 1);
    QVERIFY(asks());
    QTRY_VERIFY_WITH_TIMEOUT(asked > 0, 60'000); // at once, not at its next tick

    // Then both, and the one that stays keeps it working.
    const auto own = open("hru_this");
    QTRY_VERIFY_WITH_TIMEOUT(own->isOpen, 30'000);
    QCOMPARE(setFollowing(*own, true), 204);
    QCOMPARE(following(), 2);
    QCOMPARE(setFollowing(*desk, false), 204);
    QCOMPARE(following(), 1);
    QVERIFY(asks());
    own->stream->abort();
    QTRY_COMPARE_WITH_TIMEOUT(following(), 0, 30'000);
    QVERIFY(!asks());

    // The other computer's stream is still open, but it follows no more.
    QVERIFY(!asks());
    desk->stream->abort();
}

// docs/one-app.md, "A secondary for other computers": the switch says where it listens, and the
// list of machines stays through off and on. A second address of loopback stands for the network,
// as listening there makes no firewall ask.
void CollectorTest::letsASecondaryTakeOtherComputers()
{
    const QHostAddress second(u"127.0.0.2"_s);
    {
        QTcpServer probe;
        if (!probe.listen(second, 0))
            QSKIP("this computer has no 127.0.0.2, as macOS"); // findsASecondaryOnTheNetwork
    }
    const QString folder = m_paths->dataFolder(App::Collector);
    const QByteArray desk = "hru_desk";
    const auto names = [](const Collector &collector) {
        QStringList names;
        for (const Machine &machine : collector.machines().list())
            names.append(machine.name);
        return names;
    };

    // On: where its settings say, as a primary.
    configureSecondary("127.0.0.2", true);
    {
        Collector collector(*m_paths, Collector::Options());
        QCOMPARE(collector.start(), InstanceLock::Result::Taken);
        QVERIFY2(collector.place().startsWith("127.0.0.2"_L1), qPrintable(collector.place()));
        QVERIFY(reaches(second, collector.port()));
        QVERIFY(reaches(QHostAddress::LocalHost, collector.port())); // the programs beside it
        collector.machines().add(
            {u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of(desk), false});
        QCOMPARE(askAt(folder, second, desk, "/sessions").status, 200);
        const QList<FoundCollector> found = seekHere(*m_paths);
        QCOMPARE(found.size(), 1);
        QCOMPARE(found.first().answer.secondaryOf, u"Home"_s);
    }

    // Off: this computer alone, and the others are refused however they come.
    configureSecondary("127.0.0.2", false);
    {
        Collector collector(*m_paths, Collector::Options());
        QCOMPARE(collector.start(), InstanceLock::Result::Taken);
        QVERIFY(collector.status()["local_only"_L1].toBool());
        QVERIFY2(collector.place().startsWith("127.0.0.1"_L1), qPrintable(collector.place()));
        QVERIFY(!reaches(second, collector.port()));
        QVERIFY(reaches(QHostAddress::LocalHost, collector.port()));
        QCOMPARE(names(collector), QStringList{u"desk"_s});
        const PinnedAnswer refused = askAt(folder, QHostAddress::LocalHost, desk, "/sessions");
        QCOMPARE(refused.status, 503);
        QCOMPARE(refused.json().value_or(QJsonObject())["error"_L1].toString(), u"others_off"_s);
        // It still says whose it is, to this computer.
        const QList<FoundCollector> found = seekHere(*m_paths);
        QCOMPARE(found.size(), 1);
        QCOMPARE(found.first().answer.secondaryOf, u"Home"_s);
    }

    // On again: the same list, and the same tokens.
    configureSecondary("127.0.0.2", true);
    Collector collector(*m_paths, Collector::Options());
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    QCOMPARE(names(collector), QStringList{u"desk"_s});
    QCOMPARE(askAt(folder, second, desk, "/sessions").status, 200);
}

// Those that a secondary refuses stay on its list, and do not report to it.
void CollectorTest::countsTheComputersThatReport()
{
    for (const bool takesOthers : {true, false}) {
        configureSecondary("127.0.0.1", takesOthers);
        Collector collector(*m_paths, Collector::Options());
        QCOMPARE(collector.start(), InstanceLock::Result::Taken);
        if (takesOthers) {
            collector.machines().add(
                {u"here"_s, TokenHash::of("hrr_here"), TokenHash::of("hru_here"), true});
            collector.machines().add(
                {u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false});
        }
        QCOMPARE(collector.status()["machines"_L1].toInt(), 2);
        QCOMPARE(collector.status()["other_machines"_L1].toInt(), takesOthers ? 1 : 0);
    }
}

// The same on the network itself, where a firewall may ask: on Windows, only in CI.
void CollectorTest::findsASecondaryOnTheNetwork()
{
#ifdef Q_OS_WIN
    if (!qEnvironmentVariableIsSet("CI"))
        QSKIP("the firewall would ask about a collector on every address");
#endif
    const auto other = networkAddress();
    if (!other)
        QSKIP("this computer has no address on a network");
    // Answering discovery on the network, as a primary does.
    for (const bool takesOthers : {true, false}) {
        configureSecondary("*", takesOthers);
        QString error;
        const auto config = CollectorConfig::load(*m_paths, error);
        QVERIFY2(config, qPrintable(error));
        const DiscoveryScope scope(config->listensOn());
        const QList<InterfaceAddress> home{{QHostAddress(u"172.20.1.5"_s), 24}};
        QCOMPARE(scope.allows(QHostAddress(u"172.20.1.20"_s), home), takesOthers);
        QVERIFY(scope.allows(QHostAddress::LocalHost, home));
    }

    configureSecondary("*", true);
    Collector collector(*m_paths, Collector::Options());
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    QVERIFY(!collector.status()["local_only"_L1].toBool()); // so the app offers Pair a Machine
    QVERIFY(reaches(*other, collector.port()));
    collector.machines().add(
        {u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false});
    QCOMPARE(askAt(m_paths->dataFolder(App::Collector), *other, "hru_desk", "/sessions").status,
             200);
}

namespace
{

// What an ntfy server on this computer got, by the titles.
struct Phone {
    FakeServer server{[this](const FakeRequest &request) {
        const QJsonDocument body = QJsonDocument::fromJson(request.body);
        titles << body["title"_L1].toString();
        links << body["click"_L1].toString();
        return FakeReply{200, "{}", {}};
    }};
    QStringList titles;
    QStringList links; // empty for a notice without one
};

QByteArray sendingTo(const Phone &phone, const QByteArray &notify)
{
    return R"({"name": "Home", "port": 0, "notify": {)" + notify + R"(}, "ntfy": {"address": ")" +
           phone.server.address().toUtf8() + R"(/topic"}})";
}

qint64 tell(Collector &collector, const QString &title)
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.time = Board::defaultSettings().clock();
    notice.sessionId = u"claude:s1"_s;
    notice.title = title;
    return collector.board().addNotice(notice).id;
}

// None of these tests waits for the end of a time that is this long.
constexpr auto kNever = std::chrono::hours(1);
constexpr auto kSoon = std::chrono::milliseconds(20);

Collector::Options options(std::chrono::milliseconds firstClaim, std::chrono::milliseconds gather)
{
    Collector::Options options;
    options.claims.gather = gather; // which is that of the phones too
    options.phones.firstClaim = firstClaim;
    return options;
}

} // namespace

// docs/collector.md, "Phones only when away".
void CollectorTest::sendsToNtfyOnlyWhenAway()
{
    Phone phone;
    configure(sendingTo(phone, R"("phones": "away")"));
    Collector collector(*m_paths, options(kNever, kSoon));
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    collector.machines().add(
        {u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false});
    QString error;
    const auto local = LocalPairing::read(m_paths->dataFolder(App::Collector), &error);
    QVERIFY2(local, qPrintable(error));
    PinnedClient desk(local->fingerprint);
    desk.setAddress(u"127.0.0.1"_s, local->port);
    desk.setToken("hru_desk");
    desk.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    const auto claim = [&desk](qint64 id, qint64 idle) {
        return waitFor(desk.send("POST", "/notices/" + QByteArray::number(id) + "/claim",
                                 {{"idle_ms"_L1, idle}}))
            .status;
    };
    const auto isDecided = [&collector] {
        return collector.board().undecidedForPhones().isEmpty();
    };
    QCOMPARE(claim(tell(collector, u"at the desk"_s), 1000), 200);
    QTRY_VERIFY(isDecided());
    QCOMPARE(claim(tell(collector, u"away"_s), 600'000), 200);
    QTRY_COMPARE(phone.titles, QStringList{u"Needs input: away"_s});
}

void CollectorTest::sendsToNtfyWhatARestartLeftUndecided()
{
    Phone phone;
    configure(sendingTo(phone, R"("phones": "away")"));
    {
        Collector collector(*m_paths, options(kNever, kNever));
        QCOMPARE(collector.start(), InstanceLock::Result::Taken);
        tell(collector, u"first"_s);
        tell(collector, u"second"_s);
        QVERIFY(collector.board().phoneNoticesAfter(0).isEmpty());
    }
    QCOMPARE(phone.titles, QStringList());
    const QStringList both{u"Needs input: first"_s, u"Needs input: second"_s};
    {
        Collector collector(*m_paths, options(kNever, kNever));
        QCOMPARE(collector.start(), InstanceLock::Result::Taken);
        QTRY_COMPARE(phone.titles, both);
    }
    // Once: the next start has nothing to send, until something is new.
    Collector collector(*m_paths, options(kSoon, kNever));
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    tell(collector, u"third"_s);
    QTRY_COMPARE(phone.titles, both + QStringList{u"Needs input: third"_s});
}

void CollectorTest::sendsToNtfyAtOnceUnlessToldOtherwise()
{
    Phone phone;
    configure(sendingTo(phone, {}));
    Collector collector(*m_paths, options(kNever, kNever));
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    tell(collector, u"it"_s);
    QTRY_COMPARE(phone.titles, QStringList{u"Needs input: it"_s});
}

// docs/collector.md, "ntfy": without the app, a tap opens ntfy as it always did.
void CollectorTest::linksForNtfyOnlyWhileAViewerIsPaired()
{
    Phone phone;
    configure(sendingTo(phone, {}));
    Collector collector(*m_paths, options(kNever, kNever));
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    Machines &machines = collector.machines();
    machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false});
    tell(collector, u"no phone"_s);
    QTRY_COMPARE(phone.links, QStringList{QString()});

    PairedMachine viewer;
    viewer.name = u"phone"_s;
    viewer.viewerToken = TokenHash::of("hrv_phone");
    machines.add(viewer);
    tell(collector, u"paired"_s);
    const QString link = u"highraven:session/claude:s1"_s;
    QTRY_COMPARE(phone.links, (QStringList{QString(), link}));

    const QList<Machine> paired = machines.list();
    const auto it = std::ranges::find_if(paired, &Machine::isViewer);
    QVERIFY(it != paired.end());
    QVERIFY(machines.remove(it->id));
    tell(collector, u"removed"_s);
    QTRY_COMPARE(phone.links, (QStringList{QString(), link, QString()}));
}

HIGHRAVEN_TLS_TEST_MAIN(CollectorTest)
#include "tst_collector.moc"
