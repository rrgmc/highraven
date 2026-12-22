#include "RunningCollector.h"
#include "paired/CollectorPairer.h"
#include "paired/CollectorSearch.h"
#include "secure/TestTls.h"
#include "support/TestFolder.h"
#include "support/Wait.h"

#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

using Candidates = QList<CollectorPairer::Candidate>;

// "Connect to a collector…", with a real collector and no window.
class CollectorPairerTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void findsAndPairs();
    void findsASecondary();
    void falseAnswersOnlyAdd();
    void pairsWithATypedAddress();
    void refusesATextThatIsNoAddress();
    void triesEveryAddressAtOnce();
    void triesOnlySoManyAtOnce();
    void forgetsTheAddressesOfTheLastTry();
    void turnsAnotherCollectorAway();
    void saysWhyItFailed();
    void cancelsQuietly();
    void takesItsOldEntryOff();

private:
    // A data folder of its own for each collector, whose ports no other test can have.
    QString folder(const QString &name) const { return m_folder->data(name); }
    PairedList::Content list() const
    {
        QString error;
        return PairedList(*m_paths).load(&error).value_or(PairedList::Content());
    }

    std::unique_ptr<TestFolder> m_folder;
    std::unique_ptr<AppPaths> m_paths;
};

void CollectorPairerTest::init()
{
    m_folder = std::make_unique<TestFolder>(u"this"_s);
    m_paths = std::make_unique<AppPaths>(folder(u"this"_s));
}

void CollectorPairerTest::findsAndPairs()
{
    // In this folder, as a test copy asks at a port of its own.
    RunningCollector collector(folder(u"this"_s), u"Home"_s);
    CollectorPairer pairer(*m_paths);
    QSignalSpy found(&pairer, &CollectorPairer::found);
    pairer.seek();
    QTRY_COMPARE(found.size(), 1);
    auto candidates = found.first().first().value<Candidates>();
    QCOMPARE(candidates.size(), 1);
    QCOMPARE(candidates.first().name, u"Home"_s);
    QVERIFY(!candidates.first().isOpen && !candidates.first().isPaired);
    QVERIFY(candidates.first().secondaryOf.isEmpty());

    collector->pairing().open();
    pairer.seek();
    QTRY_COMPARE(found.size(), 2);
    candidates = found.last().first().value<Candidates>();
    QVERIFY(candidates.first().isOpen);

    QSignalSpy number(&pairer, &CollectorPairer::numberReady);
    QSignalSpy paired(&pairer, &CollectorPairer::paired);
    pairer.connectTo(candidates.first());
    QVERIFY(pairer.isPairing());
    QTRY_COMPARE(number.size(), 1);
    QCOMPARE(number.first().at(1).toString(), u"Home"_s);
    const PairingState::Request request = collector->pairing().state().request;
    QCOMPARE(request.number, number.first().first().toString());
    QCOMPARE(request.machine, machineName(*m_paths));
    pairer.confirm();
    QTest::qWait(50);
    QVERIFY(paired.isEmpty()); // one yes is not enough
    QVERIFY(collector->pairing().allow(request.id));
    QTRY_COMPARE(paired.size(), 1);
    QVERIFY(!pairer.isPairing());

    const PairedList::Content content = list();
    QCOMPARE(content.collectors.size(), 1);
    QCOMPARE(content.collectors.first(), paired.first().first().value<KnownCollector>());
    QVERIFY(collector->machines()
                .accessOf("Bearer " + content.collectors.first().uiToken, true)
                .everything);
    pairer.seek();
    QTRY_COMPARE(found.size(), 3);
    QVERIFY(found.last().first().value<Candidates>().first().isPaired);
}

// docs/one-app.md, "A secondary for other computers": the list says whose it is.
void CollectorPairerTest::findsASecondary()
{
    RunningCollector collector(folder(u"this"_s), u"Laptop"_s,
                               RunningCollector::secondaryOf(u"Home"_s));
    CollectorPairer pairer(*m_paths);
    QSignalSpy found(&pairer, &CollectorPairer::found);
    pairer.seek();
    QTRY_COMPARE(found.size(), 1);
    const auto candidates = found.first().first().value<Candidates>();
    QCOMPARE(candidates.size(), 1);
    QCOMPARE(candidates.first().name, u"Laptop"_s);
    QCOMPARE(candidates.first().secondaryOf, u"Home"_s);
}

// Everybody on the network knows the fingerprint of a collector, and can answer with it first.
void CollectorPairerTest::falseAnswersOnlyAdd()
{
    const Fingerprint home = Fingerprint::ofPublicKey("home");
    const Fingerprint evil = Fingerprint::ofPublicKey("evil");
    const auto answer = [](const Fingerprint &id, const QString &name, bool isOpen, int host) {
        return FoundCollector{{47611, id, u"1.0.0"_s, name, isOpen},
                              QHostAddress(u"192.168.7.%1"_s.arg(host))};
    };
    const auto closed = answer(home, u"Home"_s, false, 66);
    const auto renamed = answer(home, u"Attic"_s, false, 67);
    const auto rogue = answer(evil, u"Home"_s, true, 66);
    const auto real = answer(home, u"Home"_s, true, 20);
    const auto again = answer(home, u"Home"_s, true, 21); // by its other way

    const Candidates found =
        CollectorPairer::candidatesOf({closed, renamed, rogue, real, again}, {});
    QCOMPARE(found.size(), 3);
    const auto own = std::ranges::find_if(found, [&](const CollectorPairer::Candidate &one) {
        return one.id == home && one.name == u"Home"_s;
    });
    QVERIFY(own != found.end());
    QVERIFY(own->isOpen);
    QCOMPARE(own->places, (QList<HostPort>{{u"192.168.7.66"_s, 47611},
                                           {u"192.168.7.20"_s, 47611},
                                           {u"192.168.7.21"_s, 47611}}));
    QVERIFY(!found.last().isOpen);
    QCOMPARE(found.last().name, u"Attic"_s);
}

void CollectorPairerTest::pairsWithATypedAddress()
{
    RunningCollector collector(folder(u"home"_s), u"Home"_s);
    allowNext(collector->pairing());
    CollectorPairer pairer(*m_paths);
    connect(&pairer, &CollectorPairer::numberReady, &pairer, &CollectorPairer::confirm);
    QSignalSpy paired(&pairer, &CollectorPairer::paired);
    QVERIFY(pairer.connectTo(u"localhost:%1"_s.arg(collector.port())));
    QTRY_COMPARE(paired.size(), 1);
    // Kept, as discovery may not find it there.
    QCOMPARE(list().collectors.first().byHand,
             (QList<HostPort>{{u"localhost"_s, collector.port()}}));
}

void CollectorPairerTest::refusesATextThatIsNoAddress()
{
    CollectorPairer pairer(*m_paths);
    QVERIFY(!pairer.connectTo(u"my home"_s));
    QVERIFY(!pairer.isPairing());
}

void CollectorPairerTest::triesEveryAddressAtOnce()
{
    RunningCollector collector(folder(u"home"_s), u"Home"_s);
    allowNext(collector->pairing());
    QString error;
    const auto local = LocalPairing::read(collector.paths().dataFolder(App::Collector), &error);
    CollectorPairer::Candidate candidate;
    candidate.id = local->fingerprint;
    candidate.places = {{u"127.0.0.1"_s, 1}, {u"127.0.0.1"_s, collector.port()}};
    CollectorPairer pairer(*m_paths);
    connect(&pairer, &CollectorPairer::numberReady, &pairer, &CollectorPairer::confirm);
    QSignalSpy paired(&pairer, &CollectorPairer::paired);
    pairer.connectTo(candidate);
    QTRY_COMPARE(paired.size(), 1);
    QCOMPARE(list().collectors.first().last->port, collector.port());
}

// False answers can name many addresses. The right one still gets its turn.
void CollectorPairerTest::triesOnlySoManyAtOnce()
{
    RunningCollector collector(folder(u"home"_s), u"Home"_s);
    allowNext(collector->pairing());
    QTcpServer silent;
    QVERIFY(silent.listen(QHostAddress::LocalHost));
    QList<QTcpSocket *> held;
    bool isOver = false;
    connect(&silent, &QTcpServer::newConnection, &silent, [&] {
        while (QTcpSocket *socket = silent.nextPendingConnection()) {
            if (isOver)
                socket->close();
            else
                held.append(socket);
        }
    });
    QString error;
    const auto local = LocalPairing::read(collector.paths().dataFolder(App::Collector), &error);
    CollectorPairer::Candidate candidate;
    candidate.id = local->fingerprint;
    candidate.places = QList<HostPort>(kMostProbes + 4, {u"127.0.0.1"_s, silent.serverPort()});
    candidate.places.append({u"127.0.0.1"_s, collector.port()});
    CollectorPairer pairer(*m_paths);
    connect(&pairer, &CollectorPairer::numberReady, &pairer, &CollectorPairer::confirm);
    QSignalSpy paired(&pairer, &CollectorPairer::paired);
    pairer.connectTo(candidate);
    QTRY_COMPARE(held.size(), kMostProbes);
    QVERIFY(staysFalse([&] { return held.size() > kMostProbes || !paired.isEmpty(); },
                       std::chrono::milliseconds(200)));
    isOver = true;
    for (QTcpSocket *socket : std::as_const(held))
        socket->close();
    QTRY_COMPARE(paired.size(), 1);
}

// Those that were still silent end with the next try, and must not count as its own.
void CollectorPairerTest::forgetsTheAddressesOfTheLastTry()
{
    RunningCollector collector(folder(u"home"_s), u"Home"_s);
    QTcpServer silent; // takes connections, and never says a word
    QVERIFY(silent.listen(QHostAddress::LocalHost));
    const HostPort nobody{u"127.0.0.1"_s, silent.serverPort()};
    QString error;
    const auto local = LocalPairing::read(collector.paths().dataFolder(App::Collector), &error);
    CollectorPairer::Candidate candidate;
    candidate.id = local->fingerprint;
    candidate.places = {{u"127.0.0.1"_s, collector.port()}, nobody, nobody};
    CollectorPairer pairer(*m_paths);
    connect(&pairer, &CollectorPairer::numberReady, &pairer, &CollectorPairer::confirm);
    QSignalSpy failed(&pairer, &CollectorPairer::failed);
    QSignalSpy paired(&pairer, &CollectorPairer::paired);
    pairer.connectTo(candidate);
    QTRY_COMPARE(failed.size(), 1);
    QVERIFY(failed.first().first().toString().contains("not open"_L1));

    allowNext(collector->pairing());
    candidate.places.removeLast();
    pairer.connectTo(candidate);
    QTRY_VERIFY(!paired.isEmpty() || failed.size() > 1);
    QVERIFY2(failed.size() == 1, qPrintable(failed.last().first().toString()));
}

void CollectorPairerTest::turnsAnotherCollectorAway()
{
    RunningCollector collector(folder(u"home"_s), u"Home"_s);
    collector->pairing().open();
    CollectorPairer::Candidate candidate;
    candidate.id = testIdentity().fingerprint();
    candidate.places = {{u"127.0.0.1"_s, collector.port()}};
    CollectorPairer pairer(*m_paths);
    QSignalSpy failed(&pairer, &CollectorPairer::failed);
    pairer.connectTo(candidate);
    QTRY_COMPARE(failed.size(), 1);
    QVERIFY(failed.first().first().toString().contains("Another collector"_L1));
    QVERIFY(collector->pairing().state().request.id.isEmpty());
}

void CollectorPairerTest::saysWhyItFailed()
{
    RunningCollector collector(folder(u"home"_s), u"Home"_s);
    const QString address = u"127.0.0.1:%1"_s.arg(collector.port());
    CollectorPairer pairer(*m_paths);
    QSignalSpy failed(&pairer, &CollectorPairer::failed);
    QVERIFY(pairer.connectTo(address));
    QTRY_COMPARE(failed.size(), 1);
    QVERIFY(failed.last().first().toString().contains("not open"_L1));

    collector->pairing().open();
    QSignalSpy number(&pairer, &CollectorPairer::numberReady);
    QVERIFY(pairer.connectTo(address));
    QTRY_COMPARE(number.size(), 1);
    QTRY_VERIFY(!collector->pairing().state().request.id.isEmpty());
    collector->pairing().refuse(collector->pairing().state().request.id);
    QTRY_COMPARE(failed.size(), 2);
    QVERIFY(failed.last().first().toString().contains("refused"_L1));
    QVERIFY(list().collectors.isEmpty());
}

void CollectorPairerTest::cancelsQuietly()
{
    RunningCollector collector(folder(u"home"_s), u"Home"_s);
    collector->pairing().open();
    CollectorPairer pairer(*m_paths);
    QSignalSpy failed(&pairer, &CollectorPairer::failed);
    QSignalSpy number(&pairer, &CollectorPairer::numberReady);
    QVERIFY(pairer.connectTo(u"127.0.0.1:%1"_s.arg(collector.port())));
    QTRY_COMPARE(number.size(), 1);
    pairer.cancel();
    QTRY_VERIFY(collector->pairing().state().request.id.isEmpty()); // it was told
    QVERIFY(failed.isEmpty());
}

void CollectorPairerTest::takesItsOldEntryOff()
{
    RunningCollector collector(folder(u"home"_s), u"Home"_s);
    CollectorPairer pairer(*m_paths);
    connect(&pairer, &CollectorPairer::numberReady, &pairer, &CollectorPairer::confirm);
    QSignalSpy paired(&pairer, &CollectorPairer::paired);
    for (int i = 1; i <= 2; ++i) {
        allowNext(collector->pairing());
        QVERIFY(pairer.connectTo(u"127.0.0.1:%1"_s.arg(collector.port())));
        QTRY_COMPARE(paired.size(), i);
        QCOMPARE(collector->machines().list().size(), 1);
        QCOMPARE(list().collectors.size(), 1);
    }
    QCOMPARE(collector->machines().list().first().id, 2);
}

HIGHRAVEN_TLS_TEST_MAIN(CollectorPairerTest)
#include "tst_collectorpairer.moc"
