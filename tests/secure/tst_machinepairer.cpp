#include "secure/MachinePairer.h"
#include "support/Wait.h"

#include "platform/core/PrivateFiles.h"
#include "secure/CollectorPairing.h"
#include "secure/LocalPairing.h"
#include "secure/TestServer.h"
#include "secure/TestTls.h"
#include "secure/Tls.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTemporaryDir>

using namespace highraven;
using namespace std::chrono_literals;
using Failure = MachinePairer::Failure;

namespace
{

// A collector that only pairs, over TLS.
class PairingCollector
{
public:
    explicit PairingCollector(const CollectorIdentity &identity,
                              const QString &name = QStringLiteral("home"))
        : pairing(identity.fingerprint(), name,
                  [this](const PairedMachine &machine) {
                      stored.append(machine);
                      return true;
                  }),
          server(identity, [this](const QHttpServerRequest &request, auto &&responder) {
              const QJsonObject message = QJsonDocument::fromJson(request.body()).object();
              steps.append(message.value(QStringLiteral("step")).toString());
              if (silent) // as if the network were gone
                  return;
              const auto answer = pairing.handle(message, request.remoteAddress().isLoopback(),
                                                 CollectorPairing::Clock::now());
              responder.write(QJsonDocument(answer.body),
                              static_cast<QHttpServerResponder::StatusCode>(answer.status));
          })
    {
    }

    void open() { pairing.open(CollectorPairing::Clock::now()); }
    std::optional<CollectorPairing::Request> request()
    {
        return pairing.request(CollectorPairing::Clock::now());
    }
    bool allow() { return pairing.allow(request()->id, CollectorPairing::Clock::now()); }
    bool refuse() { return pairing.refuse(request()->id, CollectorPairing::Clock::now()); }

    QList<PairedMachine> stored;
    QStringList steps;
    bool silent = false;
    CollectorPairing pairing;
    TlsTestServer server;
};

// The machine's side, and what it said.
struct Machine {
    explicit Machine(const QString &name = QStringLiteral("laptop")) : pairer(name)
    {
        pairer.setPollInterval(20ms);
        QObject::connect(&pairer, &MachinePairer::numberReady, &pairer,
                         [this](const QString &given, const QString &from) {
                             number = given;
                             collector = from;
                         });
        QObject::connect(&pairer, &MachinePairer::paired, &pairer,
                         [this](const PairedCollector &given) { paired = given; });
        QObject::connect(&pairer, &MachinePairer::failed, &pairer,
                         [this](Failure why, const QString &error) {
                             failure = why;
                             text = error;
                         });
    }

    MachinePairer pairer;
    QString number;
    QString collector;
    std::optional<PairedCollector> paired;
    std::optional<Failure> failure;
    QString text;
};

const QString kHere = QStringLiteral("127.0.0.1");

// Ends the machine's TLS with a key of its own, and hands every byte on to the real collector.
class Relay : public QObject
{
public:
    Relay(const CollectorIdentity &identity, quint16 target)
    {
        m_server.setSslConfiguration(serverTls(identity));
        connect(&m_server, &QTcpServer::pendingConnectionAvailable, this, [this, target] {
            while (QTcpSocket *near = m_server.nextPendingConnection()) {
                auto *far = new QSslSocket(near);
                far->setPeerVerifyMode(QSslSocket::VerifyNone);
                connect(near, &QIODevice::readyRead, far, [this, near, far] {
                    const QByteArray data = near->readAll();
                    heard += data;
                    far->write(data);
                });
                connect(far, &QIODevice::readyRead, near, [this, near, far] {
                    const QByteArray data = far->readAll();
                    heard += data;
                    near->write(data);
                });
                far->connectToHostEncrypted(kHere, target);
                if (near->bytesAvailable() > 0)
                    emit near->readyRead();
            }
        });
        if (!m_server.listen(QHostAddress::LocalHost))
            qFatal("The relay cannot listen");
    }

    quint16 port() const { return m_server.serverPort(); }

    QByteArray heard;

private:
    QSslServer m_server;
};

} // namespace

class MachinePairerTest : public QObject
{
    Q_OBJECT

private slots:
    void pairs_data();
    void pairs();
    void needsBothUsers();
    void turnsAwayAnotherKeyThanTheClaimedOne();
    void showsAnotherNumberThroughARelay();
    void aFalseCollectorGetsNoTokenAndNoProof();
    void saysWhyItFailed_data();
    void saysWhyItFailed();
    void saysWhenNobodyAnswers();
    void survivesAShortSilence();
    void givesUpAfterALongOne();
    void cancels();
    void pairsOnTheCollectorsOwnMachine();
    void refusesALocalFileThatIsNotRight_data();
    void refusesALocalFileThatIsNotRight();
    void turnsAwayAStrangerOnTheLocalPort();
};

void MachinePairerTest::pairs_data()
{
    QTest::addColumn<bool>("isClaimed");
    QTest::newRow("found by discovery") << true;
    QTest::newRow("typed by hand") << false;
}

void MachinePairerTest::pairs()
{
    QFETCH(bool, isClaimed);
    PairingCollector collector(testIdentity());
    collector.open();
    Machine machine;
    machine.pairer.start(kHere, collector.server.port(),
                         isClaimed ? std::optional(testIdentity().fingerprint()) : std::nullopt);
    QTRY_VERIFY(!machine.number.isEmpty());
    QCOMPARE(machine.collector, QStringLiteral("home"));
    QVERIFY(collector.request());
    QCOMPARE(collector.request()->number, machine.number);
    QCOMPARE(collector.request()->machine, QStringLiteral("laptop"));
    QVERIFY(collector.allow());
    machine.pairer.confirm();
    QTRY_VERIFY(machine.paired);
    QCOMPARE(machine.paired->fingerprint, testIdentity().fingerprint());
    QCOMPARE(machine.paired->name, QStringLiteral("home"));
    QCOMPARE(machine.paired->host, kHere);
    QCOMPARE(machine.paired->port, collector.server.port());
    QCOMPARE(collector.stored.size(), 1);
    QVERIFY(collector.stored.first().reporterToken.matches(machine.paired->tokens.reporter));
    QVERIFY(collector.stored.first().uiToken.matches(machine.paired->tokens.ui));
    QVERIFY(!machine.failure);
}

void MachinePairerTest::needsBothUsers()
{
    PairingCollector collector(testIdentity());
    collector.open();
    {
        Machine machine;
        QSignalSpy allowed(&machine.pairer, &MachinePairer::allowed);
        machine.pairer.start(kHere, collector.server.port(), std::nullopt);
        QTRY_VERIFY(!machine.number.isEmpty());
        QVERIFY(collector.allow());
        QVERIFY(testing::waitForSignal(allowed));
        const qsizetype asked = collector.steps.size();
        QTRY_VERIFY(collector.steps.size() > asked + 3); // it goes on waiting for its own user
        QVERIFY(!collector.steps.contains(QStringLiteral("collect")));
        machine.pairer.confirm();
        QTRY_VERIFY(machine.paired);
        QCOMPARE(allowed.count(), 1);
    }
    collector.open();
    collector.steps.clear();
    Machine machine;
    machine.pairer.start(kHere, collector.server.port(), std::nullopt);
    QTRY_VERIFY(!machine.number.isEmpty());
    machine.pairer.confirm();
    const qsizetype asked = collector.steps.size();
    QTRY_VERIFY(collector.steps.size() > asked + 3);
    QVERIFY(!machine.paired);
    QVERIFY(collector.allow());
    QTRY_VERIFY(machine.paired);
}

void MachinePairerTest::turnsAwayAnotherKeyThanTheClaimedOne()
{
    ListeningServer other(serverTls(testIdentity(QStringLiteral("other"))));
    Machine machine;
    machine.pairer.start(kHere, other.port(), testIdentity().fingerprint());
    QTRY_VERIFY(machine.failure);
    QCOMPARE(*machine.failure, Failure::WrongServer);
    QCOMPARE(other.received(), QByteArray());
}

void MachinePairerTest::showsAnotherNumberThroughARelay()
{
    PairingCollector collector(testIdentity());
    collector.open();
    Relay relay(testIdentity(QStringLiteral("other")), collector.server.port());
    Machine machine;
    machine.pairer.start(kHere, relay.port(), std::nullopt);
    QTRY_VERIFY(!machine.number.isEmpty());
    QTRY_VERIFY(collector.request());
    // All of the messages arrived as they were sent, and the numbers still differ.
    QVERIFY(relay.heard.contains("\"commitment\""));
    QVERIFY(collector.request()->number != machine.number);
    // The users see it and say no, each on their side.
    QVERIFY(collector.refuse());
    QTRY_VERIFY(machine.failure);
    QCOMPARE(*machine.failure, Failure::Refused);
    QVERIFY(collector.stored.isEmpty());
    QVERIFY(!relay.heard.contains("\"proof\""));
}

void MachinePairerTest::aFalseCollectorGetsNoTokenAndNoProof()
{
    // It allows whatever comes, without any user.
    PairingCollector fake(testIdentity(QStringLiteral("other")));
    fake.open();
    Machine machine;
    QSignalSpy allowed(&machine.pairer, &MachinePairer::allowed);
    machine.pairer.start(kHere, fake.server.port(), std::nullopt);
    QTRY_VERIFY(fake.request());
    QVERIFY(fake.allow());
    QVERIFY(testing::waitForSignal(allowed));
    // The machine's user finds no such number on the real collector.
    machine.pairer.cancel();
    QCOMPARE(*machine.failure, Failure::Cancelled);
    QVERIFY(!machine.paired);
    QVERIFY(!fake.steps.contains(QStringLiteral("collect")));
}

void MachinePairerTest::saysWhyItFailed_data()
{
    QTest::addColumn<int>("status");
    QTest::addColumn<QByteArray>("body");
    QTest::addColumn<Failure>("why");
    const auto row = [](const char *name, int status, const QByteArray &body, Failure why) {
        QTest::newRow(name) << status << body << why;
    };
    row("closed", 403, R"({"error": "pairing_closed"})", Failure::NotOpen);
    row("busy", 409, R"({"error": "pairing_busy"})", Failure::Busy);
    row("version", 426, R"({"error": "protocol_version", "version": 2})", Failure::OtherVersion);
    row("expired", 410, R"({"error": "pairing_over", "reason": "expired"})", Failure::Expired);
    row("over", 410, R"({"error": "pairing_over", "reason": "failed"})", Failure::Failed);
    row("no JSON", 200, "hello", Failure::Failed);
    row("nothing in it", 200, "{}", Failure::Failed);
    row("another server", 404, "<html>", Failure::Failed);
    row("a huge answer", 200, "{\"id\": \"" + QByteArray(100'000, 'x') + "\"}", Failure::Failed);
}

void MachinePairerTest::saysWhyItFailed()
{
    QFETCH(int, status);
    QFETCH(QByteArray, body);
    QFETCH(Failure, why);
    TlsTestServer server(testIdentity(), [&](const QHttpServerRequest &, auto &&responder) {
        responder.write(body, "application/json",
                        static_cast<QHttpServerResponder::StatusCode>(status));
    });
    Machine machine;
    machine.pairer.start(kHere, server.port(), std::nullopt);
    QTRY_VERIFY(machine.failure);
    QCOMPARE(*machine.failure, why);
    QCOMPARE(server.requests(), 1); // never a second try by itself
}

void MachinePairerTest::saysWhenNobodyAnswers()
{
    QTcpServer closed;
    QVERIFY(closed.listen(QHostAddress::LocalHost));
    const quint16 port = closed.serverPort();
    closed.close();
    Machine machine;
    machine.pairer.start(kHere, port, std::nullopt);
    QTRY_VERIFY(machine.failure);
    QCOMPARE(*machine.failure, Failure::Unreachable);
}

void MachinePairerTest::survivesAShortSilence()
{
    PairingCollector collector(testIdentity());
    collector.open();
    Machine machine;
    // From the first question on, so that none under way keeps the long limit.
    connect(&machine.pairer, &MachinePairer::numberReady, &machine.pairer,
            [&machine] { machine.pairer.setAnswerLimit(500ms); });
    machine.pairer.start(kHere, collector.server.port(), std::nullopt);
    QTRY_VERIFY(!machine.number.isEmpty());
    collector.silent = true;
    const qsizetype asked = collector.steps.size();
    QTRY_VERIFY(collector.steps.size() > asked);
    collector.silent = false;
    machine.pairer.setAnswerLimit(5s);
    QVERIFY(collector.allow());
    machine.pairer.confirm();
    QTRY_VERIFY(machine.paired);
}

void MachinePairerTest::givesUpAfterALongOne()
{
    PairingCollector collector(testIdentity());
    collector.open();
    Machine machine;
    // From the first question on, so that none under way keeps the long limit.
    connect(&machine.pairer, &MachinePairer::numberReady, &machine.pairer,
            [&machine] { machine.pairer.setAnswerLimit(200ms); });
    machine.pairer.start(kHere, collector.server.port(), std::nullopt);
    QTRY_VERIFY(!machine.number.isEmpty());
    collector.silent = true;
    QTRY_VERIFY(machine.failure);
    QCOMPARE(*machine.failure, Failure::Unreachable);
}

void MachinePairerTest::cancels()
{
    PairingCollector collector(testIdentity());
    collector.open();
    Machine machine;
    machine.pairer.start(kHere, collector.server.port(), std::nullopt);
    QTRY_VERIFY(!machine.number.isEmpty());
    QVERIFY(collector.request());
    machine.pairer.cancel();
    QCOMPARE(*machine.failure, Failure::Cancelled);
    QTRY_VERIFY(!collector.request()); // at once, and not after its 20 s
    machine.failure.reset();
    machine.pairer.cancel();
    machine.pairer.confirm();
    QVERIFY(!machine.failure);
}

void MachinePairerTest::pairsOnTheCollectorsOwnMachine()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("collector"));
    PairingCollector collector(testIdentity()); // closed to others
    QString error;
    const auto written =
        LocalPairing::write(path, collector.server.port(), testIdentity().fingerprint(), &error);
    QVERIFY2(written, qPrintable(error));
    QVERIFY(isPrivate(LocalPairing::fileIn(path)));
    collector.pairing.setLocalSecret(written->secret);

    for (int i = 1; i <= 2; ++i) {
        Machine machine(QStringLiteral("desktop"));
        machine.pairer.startLocally(path);
        QTRY_VERIFY(machine.paired || machine.failure);
        QVERIFY2(machine.paired, qPrintable(machine.text));
        QCOMPARE(machine.paired->fingerprint, testIdentity().fingerprint());
        QCOMPARE(machine.paired->name, QStringLiteral("home"));
        QCOMPARE(collector.stored.size(), i);
        QVERIFY(collector.stored.last().isLocal);
        QVERIFY(collector.stored.last().uiToken.matches(machine.paired->tokens.ui));
        QVERIFY(machine.number.isEmpty());
    }

    // After a restart the secret is another one, and the file says which.
    const auto again =
        LocalPairing::write(path, collector.server.port(), testIdentity().fingerprint(), &error);
    QVERIFY(again);
    QVERIFY(again->secret != written->secret);
    Machine machine;
    machine.pairer.startLocally(path);
    QTRY_VERIFY(machine.failure);
    QCOMPARE(*machine.failure, Failure::Failed);
}

void MachinePairerTest::refusesALocalFileThatIsNotRight_data()
{
    QTest::addColumn<QByteArray>("content");
    const QByteArray hex(64, 'a');
    const auto file = [&](const QByteArray &port, const QByteArray &key, const QByteArray &secret) {
        return "{\"port\": " + port + ", \"fingerprint\": \"" + key + "\", \"secret\": \"" +
               secret + "\"}";
    };
    QTest::newRow("missing") << QByteArray();
    QTest::newRow("not JSON") << QByteArray("hello");
    QTest::newRow("no port") << file("0", hex, hex);
    QTest::newRow("a large port") << file("70000", hex, hex);
    QTest::newRow("no key") << file("1", "", hex);
    QTest::newRow("no secret") << file("1", hex, "");
}

void MachinePairerTest::refusesALocalFileThatIsNotRight()
{
    QFETCH(QByteArray, content);
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("collector"));
    QVERIFY(ensurePrivateFolder(path));
    if (!content.isEmpty()) {
        QFile file(LocalPairing::fileIn(path));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
        file.close();
        QVERIFY(makePrivate(file.fileName()));
    }
    Machine machine;
    machine.pairer.startLocally(path);
    QVERIFY(!machine.failure); // not from inside the call
    QTRY_VERIFY(machine.failure);
    QCOMPARE(*machine.failure, Failure::Unreachable);
    QVERIFY2(machine.text.contains(QStringLiteral("pairing.json")), qPrintable(machine.text));
}

void MachinePairerTest::turnsAwayAStrangerOnTheLocalPort()
{
    // The collector is stopped, and another user's program took its port.
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("collector"));
    ListeningServer stranger(serverTls(testIdentity(QStringLiteral("other"))));
    QString error;
    const auto written =
        LocalPairing::write(path, stranger.port(), testIdentity().fingerprint(), &error);
    QVERIFY2(written, qPrintable(error));
    Machine machine;
    machine.pairer.startLocally(path);
    QTRY_VERIFY(machine.failure);
    QCOMPARE(*machine.failure, Failure::WrongServer);
    QCOMPARE(stranger.received(), QByteArray()); // above all not the secret
}

HIGHRAVEN_TLS_TEST_MAIN(MachinePairerTest)
#include "tst_machinepairer.moc"
