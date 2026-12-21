#include "RunningCollector.h"
#include "paired/CollectorMover.h"
#include "paired/CollectorWatch.h"
#include "secure/TestServer.h"
#include "secure/TestTls.h"
#include "secure/Tls.h"
#include "support/TestFolder.h"
#include "support/Wait.h"

#include <QHttpServerResponse>
#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr int kLong = 30000;

CollectorLink::Timing quick()
{
    return {.lookEvery = 50ms,
            .firstPause = 50ms,
            .lastPause = 200ms,
            .searchFor = 100ms,
            .lookAtFiles = 200ms};
}

CollectorMover::Options quickMoves()
{
    return {.checkEvery = 50ms,
            .lookEvery = 200ms,
            .answerLimit = 10s,
            .keepAside = std::chrono::days(30)};
}

Fingerprint idOf(const RunningCollector &collector)
{
    QString error;
    const auto local = LocalPairing::read(collector.paths().dataFolder(App::Collector), &error);
    if (!local)
        qFatal("no identity: %s", qPrintable(error));
    return local->fingerprint;
}

// What the config.json of a collector that took the place of `home` says (docs/protocol.md,
// "Making a secondary the primary").
QJsonObject replacing(const Fingerprint &home, const QString &since)
{
    return {{u"replaces"_s, QJsonObject{{u"name"_s, u"Home"_s},
                                        {u"fingerprint"_s, home.toString()},
                                        {u"since"_s, since}}}};
}

} // namespace

class CollectorMoverTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void movesFromASilentOneAfterAYes();
    void believesNoStrangerWithASuccessorsName();
    void offersNoSecondaryThatWasTakenBack();
    void movesWhereTheOldOneSaysItMoved();
    void offersTheFirstOfTwoNewPrimaries();
    void forgetsWhatItKeptAside();

private:
    // A data folder of its own for each collector, whose ports no other test can have.
    QString folder(const QString &name) const { return m_folder->data(name); }
    PairedList::Content list() const
    {
        QString error;
        const auto content = PairedList(*m_paths).load(&error);
        if (!content)
            qFatal("cannot read the list: %s", qPrintable(error));
        return *content;
    }
    // Home, with this computer paired, and secondaries of its own that it names as successors.
    void startHome(const QStringList &secondaries);
    // A collector that took Home's place, with the copy of Home's machines that it made as a
    // secondary.
    std::unique_ptr<RunningCollector> startNewPrimary(const QString &name, const QString &since);
    // The watch and the mover of this computer's Reporter, once Reporter has heard of Home's
    // successors. Home stops then.
    void startWatching(bool waitsForSuccessors = true);
    // Long enough after Home went silent.
    void letHomeBeSilent();

    std::unique_ptr<TestFolder> m_folder;
    std::unique_ptr<AppPaths> m_paths; // of this computer's programs
    std::unique_ptr<RunningCollector> m_home;
    Fingerprint m_homeId;
    QHash<QString, std::shared_ptr<RunningCollector>> m_collectors;
    std::shared_ptr<CollectorRanking::Time> m_now;
    std::unique_ptr<CollectorWatch> m_watch;
    std::unique_ptr<CollectorMover> m_mover;
};

void CollectorMoverTest::init()
{
    m_folder = std::make_unique<TestFolder>(u"this"_s);
    m_paths = std::make_unique<AppPaths>(folder(u"this"_s));
    m_now = std::make_shared<CollectorRanking::Time>(1000s);
}

void CollectorMoverTest::cleanup()
{
    m_mover.reset();
    m_watch.reset();
    m_collectors.clear();
    m_home.reset();
}

void CollectorMoverTest::startHome(const QStringList &secondaries)
{
    m_home = std::make_unique<RunningCollector>(folder(u"home"_s), u"Home"_s);
    m_homeId = idOf(*m_home);
    Machines &machines = (*m_home)->machines();
    machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false});
    qint64 id = 1;
    for (const QString &name : secondaries) {
        ++id;
        machines.add({name.toLower(), TokenHash::of("hrr_" + name.toUtf8()),
                      TokenHash::of("hru_" + name.toUtf8()), false});
        if (!machines.allowSecondary(id, true) || !machines.askSecondary(id)->isAllowed)
            qFatal("cannot make a secondary");
    }
    KnownCollector home;
    home.id = m_homeId;
    home.name = u"Home"_s;
    home.reporterToken = "hrr_desk";
    home.uiToken = "hru_desk";
    home.last = HostPort{u"127.0.0.1"_s, m_home->port()};
    QString error;
    if (!PairedList(*m_paths).change(
            [&home](PairedList::Content &content) { content.collectors = {home}; }, &error))
        qFatal("cannot write the list: %s", qPrintable(error));
}

std::unique_ptr<RunningCollector> CollectorMoverTest::startNewPrimary(const QString &name,
                                                                      const QString &since)
{
    auto collector = std::make_unique<RunningCollector>(folder(name.toLower()), name,
                                                        replacing(m_homeId, since));
    Machines &machines = (*m_home)->machines();
    const QList<Machine> all = machines.list();
    const auto own = std::ranges::find(all, name.toLower(), &Machine::name);
    if (own == all.end() || !machines.nameCollector(own->id, {name, idOf(*collector)}))
        qFatal("cannot name the collector of a secondary");
    (*collector)->machines().keepPrimaryMachines(machines.successorMachines({u"Home"_s, m_homeId}));
    return collector;
}

void CollectorMoverTest::startWatching(bool waitsForSuccessors)
{
    const auto now = m_now;
    m_watch = std::make_unique<CollectorWatch>(*m_paths, TokenKind::Reporter, quick(),
                                               [now] { return *now; });
    QVERIFY(m_watch->start());
    if (waitsForSuccessors) {
        const qint64 revision = (*m_home)->machines().successorsRevision();
        QTRY_VERIFY_WITH_TIMEOUT(list().collectors.first().successors.revision == revision, kLong);
    }
    m_mover = std::make_unique<CollectorMover>(*m_watch, u"desk"_s, quickMoves());
    m_mover->start();
}

void CollectorMoverTest::letHomeBeSilent()
{
    m_home->stop();
    QTRY_COMPARE_WITH_TIMEOUT(m_watch->main()->state(), CollectorLink::State::Silent, kLong);
    // Nothing is asked before the main collector counts it silent.
    m_mover->lookNow();
    QVERIFY(!waitUntil([this] { return !m_mover->offers().isEmpty(); }, 300ms));
    *m_now += 11s;
    m_mover->lookNow();
}

void CollectorMoverTest::movesFromASilentOneAfterAYes()
{
    startHome({u"Laptop"_s});
    const auto laptop = startNewPrimary(u"Laptop"_s, u"2026-03-01T10:00:00.000Z"_s);
    const Fingerprint laptopId = idOf(*laptop);
    startWatching();
    QCOMPARE(list().collectors.first().successors.successors,
             (QList<Successor>{{u"Laptop"_s, laptopId}}));
    letHomeBeSilent();
    // Where Laptop is: typed by the user, as discovery finds only Home's port in a test.
    m_mover->lookAt({u"127.0.0.1"_s, laptop->port()});
    QTRY_COMPARE_WITH_TIMEOUT(m_mover->offers().size(), 1, kLong);
    const CollectorMover::Offer offer = m_mover->offers().first();
    QCOMPARE(offer.claim.fromName, u"Home"_s);
    QCOMPARE(offer.claim.to.name, u"Laptop"_s);
    QVERIFY(offer.claim.to.id == laptopId);
    QVERIFY(offer.others.isEmpty());
    QCOMPARE(offer.claim.since,
             QDateTime::fromString(u"2026-03-01T10:00:00.000Z"_s, Qt::ISODateWithMs));

    QSignalSpy moved(m_mover.get(), &CollectorMover::moved);
    QString error;
    QVERIFY2(m_mover->accept(m_homeId, laptopId, &error), qPrintable(error));
    QVERIFY(m_mover->offers().isEmpty()); // the yes counts for every program of this computer
    QTRY_COMPARE_WITH_TIMEOUT(moved.size(), 1, kLong);
    QCOMPARE(moved.first(), (QVariantList{u"Home"_s, u"Laptop"_s}));

    // Laptop in Home's place, with tokens of its own, and Home aside.
    const PairedList::Content content = list();
    QCOMPARE(content.collectors.size(), 1);
    const KnownCollector &now = content.collectors.first();
    QVERIFY(now.id == laptopId);
    QCOMPARE(now.name, u"Laptop"_s);
    QCOMPARE(kindOfToken(now.reporterToken), TokenKind::Reporter);
    QVERIFY(now.collectorToken.isEmpty());
    QCOMPARE(content.moved.size(), 1);
    QVERIFY(content.moved.first().collector.id == m_homeId);
    QVERIFY(content.moved.first().to == laptopId);
    QVERIFY(content.moving.isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(m_watch->main()->isAnswering(), kLong);
    // Under the name that Home knew it by, once.
    const QList<Machine> machines = (*laptop)->machines().list();
    QCOMPARE(std::ranges::count(machines, u"desk"_s, &Machine::name), 1);
    QCOMPARE((*laptop)->machines().waiting().size(), 1); // the one of Laptop's own computer
    QVERIFY(m_mover->lastError().isEmpty());
}

// Only the key that Home named counts, whatever the name.
void CollectorMoverTest::believesNoStrangerWithASuccessorsName()
{
    startHome({u"Laptop"_s});
    const auto laptop = startNewPrimary(u"Laptop"_s, u"2026-03-01T10:00:00.000Z"_s);
    // Another collector with the same name, which says the same, at the address that is tried.
    putTestIdentity(AppPaths(folder(u"stranger"_s)).dataFolder(App::Collector), u"stranger"_s);
    RunningCollector stranger(folder(u"stranger"_s), u"Laptop"_s,
                              replacing(m_homeId, u"2026-02-01T10:00:00.000Z"_s));
    stranger->machines().keepPrimaryMachines(
        (*m_home)->machines().successorMachines({u"Home"_s, m_homeId}));
    startWatching();
    letHomeBeSilent();
    QSignalSpy looked(m_mover.get(), &CollectorMover::looked);
    m_mover->lookAt({u"127.0.0.1"_s, stranger.port()});
    QTRY_VERIFY_WITH_TIMEOUT(looked.size() >= 2, kLong);
    QVERIFY(m_mover->offers().isEmpty());
    QVERIFY(stranger->machines().list().isEmpty());
    // Laptop itself, at its own address.
    m_mover->lookAt({u"127.0.0.1"_s, laptop->port()});
    QTRY_COMPARE_WITH_TIMEOUT(m_mover->offers().size(), 1, kLong);
    QVERIFY(m_mover->offers().first().claim.to.id == idOf(*laptop));
}

void CollectorMoverTest::offersNoSecondaryThatWasTakenBack()
{
    startHome({u"Laptop"_s});
    const auto laptop = startNewPrimary(u"Laptop"_s, u"2026-03-01T10:00:00.000Z"_s);
    startWatching();
    QCOMPARE(list().collectors.first().successors.successors.size(), 1);
    // Home's owner takes it back before Home is lost.
    Machines &machines = (*m_home)->machines();
    QVERIFY(machines.allowSecondary(2, false));
    QTRY_VERIFY_WITH_TIMEOUT(
        list().collectors.first().successors.revision == machines.successorsRevision(), kLong);
    QVERIFY(list().collectors.first().successors.successors.isEmpty());
    letHomeBeSilent();
    QSignalSpy looked(m_mover.get(), &CollectorMover::looked);
    m_mover->lookAt({u"127.0.0.1"_s, laptop->port()});
    QVERIFY(!waitUntil([this] { return !m_mover->offers().isEmpty(); }, 1s));
    QVERIFY(m_mover->offers().isEmpty());
}

// Home stepped down, and says so (docs/protocol.md, "Stepping down").
void CollectorMoverTest::movesWhereTheOldOneSaysItMoved()
{
    startHome({u"Laptop"_s});
    // Home as it answers after stepping down: every token is refused with "moved", naming Laptop.
    const QString identityName = u"stepped down"_s; // a temporary would seem to dangle to gcc
    const CollectorIdentity &identity = testIdentity(identityName);
    m_homeId = identity.fingerprint();
    const auto laptop = startNewPrimary(u"Laptop"_s, u"2026-03-01T10:00:00.000Z"_s);
    m_home->stop();
    const Fingerprint laptopId = idOf(*laptop);
    TlsTestServer home(identity, [laptopId](const QHttpServerRequest &,
                                            QHttpServerResponder &&responder) {
        responder.write(QJsonDocument(QJsonObject{
                            {u"error"_s, u"moved"_s},
                            {u"message"_s, u"this collector stepped down"_s},
                            {u"primary"_s, QJsonObject{{u"name"_s, u"Laptop"_s},
                                                       {u"fingerprint"_s, laptopId.toString()}}}}),
                        QHttpServerResponder::StatusCode::Unauthorized);
    });
    QString error;
    QVERIFY(PairedList(*m_paths).change(
        [this, &home](PairedList::Content &content) {
            content.collectors.first().id = m_homeId;
            content.collectors.first().last = HostPort{u"127.0.0.1"_s, home.port()};
        },
        &error));
    startWatching(false);
    QTRY_COMPARE_WITH_TIMEOUT(m_watch->main()->state(), CollectorLink::State::Refused, kLong);
    QVERIFY(m_watch->main()->movedTo());
    QCOMPARE(m_watch->main()->movedTo()->name, u"Laptop"_s);
    // Not silent: its word is enough.
    m_mover->lookAt({u"127.0.0.1"_s, laptop->port()});
    QTRY_COMPARE_WITH_TIMEOUT(m_mover->offers().size(), 1, kLong);
    QVERIFY(m_mover->accept(m_homeId, laptopId, &error));
    QTRY_VERIFY_WITH_TIMEOUT(list().collectors.first().id == laptopId, kLong);
    QTRY_VERIFY_WITH_TIMEOUT(m_watch->main()->isAnswering(), kLong);
}

// docs/protocol.md, "Two secondaries that both became the primary": the earlier one is offered,
// and the other is named to it.
void CollectorMoverTest::offersTheFirstOfTwoNewPrimaries()
{
    startHome({u"Laptop"_s, u"Attic"_s});
    const auto laptop = startNewPrimary(u"Laptop"_s, u"2026-03-02T10:00:00.000Z"_s);
    const auto attic = startNewPrimary(u"Attic"_s, u"2026-03-01T10:00:00.000Z"_s);
    startWatching();
    QCOMPARE(list().collectors.first().successors.successors.size(), 2);
    letHomeBeSilent();
    m_mover->lookAt({u"127.0.0.1"_s, laptop->port()});
    m_mover->lookAt({u"127.0.0.1"_s, attic->port()});
    QTRY_VERIFY_WITH_TIMEOUT(
        m_mover->offers().size() == 1 && m_mover->offers().first().others.size() == 1, kLong);
    const CollectorMover::Offer offer = m_mover->offers().first();
    QCOMPARE(offer.claim.to.name, u"Attic"_s);
    QCOMPARE(offer.others.first().to.name, u"Laptop"_s);
    QTest::ignoreMessage(QtWarningMsg,
                         QRegularExpression(u"moved here, and says that Laptop took the place"_s));
    QString error;
    QVERIFY(m_mover->accept(m_homeId, offer.claim.to.id, &error));
    QTRY_VERIFY_WITH_TIMEOUT(list().collectors.first().id == offer.claim.to.id, kLong);
    QVERIFY((*laptop)->machines().list().isEmpty());
}

void CollectorMoverTest::forgetsWhatItKeptAside()
{
    KnownCollector home;
    home.id = Fingerprint::ofPublicKey("home");
    home.name = u"Home"_s;
    home.reporterToken = "hrr_home";
    home.uiToken = "hru_home";
    KnownCollector laptop = home;
    laptop.id = Fingerprint::ofPublicKey("laptop");
    laptop.name = u"Laptop"_s;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    QString error;
    QVERIFY(PairedList(*m_paths).change(
        [&](PairedList::Content &content) {
            content.collectors = {laptop};
            content.moved = {{home, laptop.id, now.addDays(-31)}, {home, laptop.id, now}};
            content.moved[1].collector.id = Fingerprint::ofPublicKey("office");
        },
        &error));
    m_watch = std::make_unique<CollectorWatch>(*m_paths, TokenKind::Reporter, quick());
    QVERIFY(m_watch->start());
    m_mover = std::make_unique<CollectorMover>(*m_watch, u"desk"_s, quickMoves());
    m_mover->start();
    QTRY_COMPARE_WITH_TIMEOUT(list().moved.size(), 1, kLong);
    QVERIFY(list().moved.first().collector.id == Fingerprint::ofPublicKey("office"));
}

HIGHRAVEN_TLS_TEST_MAIN(CollectorMoverTest)
#include "tst_collectormover.moc"
