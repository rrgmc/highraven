#include "discovery/CollectorSeeker.h"
#include "discovery/DiscoveryResponder.h"
#include "support/Wait.h"

#include <QElapsedTimer>
#include <QNetworkDatagram>
#include <QSignalSpy>

using namespace highraven;
using namespace std::chrono_literals;

namespace
{

const QHostAddress kHere(QHostAddress::LocalHost);
// Of documentation (RFC 5737). No machine has it, and no system sends to it from loopback.
const QHostAddress kNowhere(QStringLiteral("192.0.2.1"));

DiscoveryAnswer named(const QString &name, quint16 port = 47611)
{
    return {port, Fingerprint::ofPublicKey(name.toUtf8()), QStringLiteral("0.4.0"), name, false};
}

// Answers with whatever it is told, so one socket can stand in for a network of collectors.
class FakeNetwork : public QObject
{
public:
    explicit FakeNetwork(const QList<QByteArray> &answers, const QHostAddress &address = kHere,
                         quint16 port = 0)
        : m_answers(answers)
    {
        connect(&m_socket, &QUdpSocket::readyRead, this, [this] {
            while (m_socket.hasPendingDatagrams()) {
                const QNetworkDatagram request = m_socket.receiveDatagram();
                if (request.data() != kDiscoveryRequest)
                    continue;
                ++requests;
                if (requests <= ignored)
                    continue;
                for (const QByteArray &answer : std::as_const(m_answers)) {
                    m_socket.writeDatagram(answer, request.senderAddress(),
                                           static_cast<quint16>(request.senderPort()));
                }
            }
        });
        m_socket.bind(address, port);
    }

    quint16 port() const { return m_socket.localPort(); } // 0 when it is taken

    int requests = 0;
    int ignored = 0; // of the first requests, as if they were lost

private:
    QUdpSocket m_socket;
    QList<QByteArray> m_answers;
};

struct Outcome {
    QList<FoundCollector> found;
    QString error;
    bool isFinished = false;
};

// On loopback only: a test asks nobody else.
Outcome seek(quint16 port, std::chrono::milliseconds wait = 600ms,
             const QList<QHostAddress> &targets = {kHere}, const QHostAddress &from = kHere)
{
    CollectorSeeker seeker(port);
    seeker.setTargets(from, targets);
    seeker.setWait(wait);
    Outcome outcome;
    QObject::connect(&seeker, &CollectorSeeker::finished, &seeker,
                     [&](const QList<FoundCollector> &found, const QString &error) {
                         outcome = {found, error, true};
                     });
    seeker.start();
    if (!testing::waitUntil([&] { return outcome.isFinished; }))
        qWarning("the seeker did not finish");
    return outcome;
}

quint16 freePort()
{
    QUdpSocket socket;
    socket.bind(kHere, 0);
    return socket.localPort();
}

} // namespace

class DiscoveryTest : public QObject
{
    Q_OBJECT

private slots:
    void findsACollector();
    void saysWhetherPairingIsOpenNow();
    void waitsForEveryAnswer();
    void keepsTheNewestAnswerOfEach();
    void ignoresWhatMakesNoSense();
    void asksAgainWhenTheFirstWasLost();
    void findsNobody();
    void saysWhenItCannotAsk();
    void asksTheOthersWhenOneCannotBeReached();
    void canBeCancelledAndStartedAgain();
    void ignoresAnotherSender();
    void keepsOnlySoManyOfOneAddress();
    void keepsOnlySoMany();
    void answersOnlyTheRequest();
    void goesOnAfterASenderLeft();
    void saysWhenItsPortIsTaken();
};

void DiscoveryTest::findsACollector()
{
    DiscoveryResponder responder(DiscoveryScope(QStringLiteral("127.0.0.1")),
                                 [] { return named(QStringLiteral("home")); });
    QString error;
    QVERIFY2(responder.listen(0, &error), qPrintable(error));
    QElapsedTimer timer;
    timer.start();
    const Outcome outcome = seek(responder.port());
    QVERIFY(timer.elapsed() >= 550); // not at the first answer
    QCOMPARE(outcome.error, QString());
    QCOMPARE(outcome.found.size(), 1);
    QCOMPARE(outcome.found.first().answer, named(QStringLiteral("home")));
    QCOMPARE(outcome.found.first().address, kHere);
}

void DiscoveryTest::saysWhetherPairingIsOpenNow()
{
    bool isOpen = false;
    DiscoveryResponder responder(DiscoveryScope(QStringLiteral("127.0.0.1")), [&] {
        DiscoveryAnswer answer = named(QStringLiteral("home"));
        answer.isOpenForPairing = isOpen;
        return answer;
    });
    QString error;
    QVERIFY(responder.listen(0, &error));
    QCOMPARE(seek(responder.port(), 100ms).found.value(0).answer.isOpenForPairing, false);
    isOpen = true;
    QCOMPARE(seek(responder.port(), 100ms).found.value(0).answer.isOpenForPairing, true);
}

void DiscoveryTest::waitsForEveryAnswer()
{
    FakeNetwork network({*named(QStringLiteral("home")).toDatagram(),
                         *named(QStringLiteral("laptop")).toDatagram(),
                         *named(QStringLiteral("work"), 5000).toDatagram()});
    const Outcome outcome = seek(network.port());
    QCOMPARE(outcome.found.size(), 3);
    QCOMPARE(outcome.found.at(0).answer.name, QStringLiteral("home"));
    QCOMPARE(outcome.found.at(1).answer.name, QStringLiteral("laptop"));
    QCOMPARE(outcome.found.at(2).answer.port, 5000);
}

void DiscoveryTest::keepsTheNewestAnswerOfEach()
{
    DiscoveryAnswer later = named(QStringLiteral("home"));
    later.isOpenForPairing = true;
    // The same key on another port is another way to reach it.
    const DiscoveryAnswer elsewhere = named(QStringLiteral("home"), 5000);
    FakeNetwork network({*named(QStringLiteral("home")).toDatagram(), *later.toDatagram(),
                         *elsewhere.toDatagram()});
    const Outcome outcome = seek(network.port());
    QCOMPARE(network.requests, 2);
    QCOMPARE(outcome.found, QList<FoundCollector>({{later, kHere}, {elsewhere, kHere}}));
}

void DiscoveryTest::ignoresWhatMakesNoSense()
{
    FakeNetwork network({"", "hello", "{}", QByteArray(2000, 'x'),
                         QByteArray(kDiscoveryRequest.toByteArray()),
                         *named(QStringLiteral("home")).toDatagram()});
    const Outcome outcome = seek(network.port());
    QCOMPARE(outcome.found.size(), 1);
    QCOMPARE(outcome.error, QString());
}

void DiscoveryTest::asksAgainWhenTheFirstWasLost()
{
    FakeNetwork network({*named(QStringLiteral("home")).toDatagram()});
    network.ignored = 1;
    QCOMPARE(seek(network.port()).found.size(), 1);
    QCOMPARE(network.requests, 2);
}

void DiscoveryTest::findsNobody()
{
    const Outcome outcome = seek(freePort(), 200ms);
    QVERIFY(outcome.isFinished);
    QVERIFY(outcome.found.isEmpty());
    QCOMPARE(outcome.error, QString());
}

void DiscoveryTest::saysWhenItCannotAsk()
{
    for (const Outcome &outcome : {seek(5000, 5s, {kHere}, kNowhere), seek(5000, 5s, {kNowhere})}) {
        QVERIFY(outcome.isFinished);
        QVERIFY(outcome.found.isEmpty());
        QVERIFY(!outcome.error.isEmpty());
    }
}

void DiscoveryTest::asksTheOthersWhenOneCannotBeReached()
{
    FakeNetwork network({*named(QStringLiteral("home")).toDatagram()});
    const Outcome outcome = seek(network.port(), 300ms, {kNowhere, kHere});
    QCOMPARE(outcome.found.size(), 1);
    QCOMPARE(outcome.error, QString());
}

void DiscoveryTest::canBeCancelledAndStartedAgain()
{
    FakeNetwork network({*named(QStringLiteral("home")).toDatagram()});
    CollectorSeeker seeker(network.port());
    seeker.setTargets(kHere, {kHere});
    seeker.setWait(300ms);
    QSignalSpy finished(&seeker, &CollectorSeeker::finished);
    seeker.start();
    QTRY_VERIFY(network.requests > 0);
    QVERIFY(seeker.isRunning());
    seeker.cancel();
    QVERIFY(!seeker.isRunning());
    QVERIFY(
        testing::staysFalse([&] { return !finished.isEmpty(); }, 500ms)); // nothing comes any more
    seeker.start();
    seeker.start(); // anew, not twice
    QVERIFY(testing::waitForSignal(finished));
    QCOMPARE(finished.count(), 1);
    QCOMPARE(finished.first().first().value<QList<FoundCollector>>().size(), 1);
}

void DiscoveryTest::ignoresAnotherSender()
{
    // Somebody who sees the request, and answers from a port that no collector listens on.
    QUdpSocket stranger;
    QVERIFY(stranger.bind(kHere, 0));
    QUdpSocket collector;
    QVERIFY(collector.bind(kHere, 0));
    connect(&collector, &QUdpSocket::readyRead, &stranger, [&] {
        const QNetworkDatagram request = collector.receiveDatagram();
        stranger.writeDatagram(*named(QStringLiteral("stranger")).toDatagram(),
                               request.senderAddress(), static_cast<quint16>(request.senderPort()));
    });
    QVERIFY(seek(collector.localPort(), 300ms).found.isEmpty());
}

void DiscoveryTest::keepsOnlySoManyOfOneAddress()
{
    QList<QByteArray> answers;
    for (int i = 0; i < 200; ++i)
        answers.append(*named(QStringLiteral("collector %1").arg(i)).toDatagram());
    FakeNetwork network(answers);
    QCOMPARE(seek(network.port()).found.size(), CollectorSeeker::kMostOfOne);
}

void DiscoveryTest::keepsOnlySoMany()
{
    QList<QByteArray> answers;
    for (int i = 0; i < CollectorSeeker::kMostOfOne; ++i)
        answers.append(*named(QStringLiteral("collector %1").arg(i)).toDatagram());
    std::vector<std::unique_ptr<FakeNetwork>> networks;
    QList<QHostAddress> addresses;
    quint16 port = 0;
    for (quint32 i = 0; i < 10; ++i) {
        addresses.append(QHostAddress(kHere.toIPv4Address() + i));
        networks.push_back(std::make_unique<FakeNetwork>(answers, addresses.last(), port));
        if (networks.back()->port() == 0)
            QSKIP("this computer has only one loopback address, or another program has the port");
        port = networks.back()->port();
    }
    QCOMPARE(seek(port, 600ms, addresses).found.size(), CollectorSeeker::kMost);
}

void DiscoveryTest::answersOnlyTheRequest()
{
    DiscoveryResponder responder(DiscoveryScope(QStringLiteral("127.0.0.1")),
                                 [] { return named(QStringLiteral("home")); });
    QString error;
    QVERIFY(responder.listen(0, &error));
    QUdpSocket sender;
    QVERIFY(sender.bind(kHere, 0));
    const QByteArray request = kDiscoveryRequest.toByteArray();
    for (const QByteArray &junk :
         {QByteArray(), QByteArray("hello"), request + '\n', request.toUpper(), request.chopped(1),
          QByteArray("highraven discover v2"), QByteArray(5000, 'x')})
        sender.writeDatagram(junk, kHere, responder.port());
    // The right one, three times over, as it arrives by several addresses.
    for (int i = 0; i < 3; ++i)
        sender.writeDatagram(request, kHere, responder.port());
    QTRY_VERIFY(sender.hasPendingDatagrams());
    QVERIFY(DiscoveryAnswer::parse(sender.receiveDatagram().data()));
    QVERIFY(testing::staysFalse([&] { return sender.hasPendingDatagrams(); }, 200ms));
}

void DiscoveryTest::goesOnAfterASenderLeft()
{
    DiscoveryResponder responder(DiscoveryScope(QStringLiteral("127.0.0.1")),
                                 [] { return named(QStringLiteral("home")); });
    QString error;
    QVERIFY(responder.listen(0, &error));
    // The answer finds no port, which Windows reports to the socket that sent it.
    for (int i = 0; i < 5; ++i) {
        QUdpSocket sender;
        QVERIFY(sender.bind(kHere, 0));
        sender.writeDatagram(kDiscoveryRequest.toByteArray(), kHere, responder.port());
        sender.close();
        QTest::qWait(20);
    }
    QCOMPARE(seek(responder.port(), 300ms).found.size(), 1);
}

void DiscoveryTest::saysWhenItsPortIsTaken()
{
    const DiscoveryScope scope(QStringLiteral("127.0.0.1"));
    const auto answer = [] { return named(QStringLiteral("home")); };
    DiscoveryResponder first(scope, answer);
    DiscoveryResponder second(scope, answer);
    QString error;
    QVERIFY(first.listen(0, &error));
    QVERIFY(!second.listen(first.port(), &error));
    QVERIFY2(error.contains(QString::number(first.port())), qPrintable(error));
}

QTEST_GUILESS_MAIN(DiscoveryTest)
#include "tst_discovery.moc"
