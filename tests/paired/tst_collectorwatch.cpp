#include "RunningCollector.h"
#include "collector/QtHttpServer.h"
#include "paired/CollectorPairer.h"
#include "paired/CollectorSearch.h"
#include "paired/CollectorWatch.h"
#include "secure/TestTls.h"
#include "secure/Tls.h"
#include "support/TestFolder.h"
#include "support/VirtualTime.h"
#include "support/Wait.h"

#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <algorithm>
#include <memory>
#include <vector>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

// Quick, so that the tests need not wait.
CollectorLink::Timing quick()
{
    return {.lookEvery = 50ms,
            .firstPause = 50ms,
            .lastPause = 200ms,
            .searchFor = 100ms,
            .lookAtFiles = 200ms};
}

KnownCollector pairedWith(const RunningCollector &collector, const QString &name)
{
    KnownCollector known;
    QString error;
    const auto local = LocalPairing::read(collector.paths().dataFolder(App::Collector), &error);
    known.id = local->fingerprint;
    known.name = name;
    known.watcherToken = "r-" + name.toUtf8();
    known.uiToken = "u-" + name.toUtf8();
    known.last = HostPort{u"127.0.0.1"_s, collector.port()};
    collector->machines().add(
        {u"this one"_s, TokenHash::of(known.watcherToken), TokenHash::of(known.uiToken), false});
    return known;
}

} // namespace

class CollectorWatchTest : public QObject
{
    Q_OBJECT

public:
    // Its links look again and again, so time has to pass while the test waits for one.
    static void initMain() { VirtualTime::install().passWhileWaiting(); }

private slots:
    void init();
    void pairsOnceWithTheCollectorOfThisComputer();
    void leavesAnOwnOneAloneThatWasTakenOff();
    void pairsAgainWithAnOwnOneThatTakesItForAnother_data();
    void pairsAgainWithAnOwnOneThatTakesItForAnother();
    void usesAnotherOneOnceTheUserSaysSo();
    void endsTheYesWhenTheMainOneIsBack();
    void staysWhileItsStreamLives();
    void findsItAgainAtAnotherPort();
    void searchesAgainSoon();
    void triesTheAddressesByHand();
    void triesManyAddressesInTurn();
    void givesNothingToAnotherKey();
    void saysThatItWasRemoved();
    void takesWhatAnotherProgramPaired();
    void goesOnWithADamagedList();
    void readsAgainWhatItCouldNotRead();
    void tellsWhoIsFollowed();
    void asksNobodyWhilePaused();
    void keepsTheSecondariesOfEachCollector();

private:
    // A data folder of its own for each collector, whose ports no other test can have.
    QString folder(const QString &name) const { return m_folder->data(name); }
    bool store(const QList<KnownCollector> &collectors)
    {
        QString error;
        return PairedList(*m_paths).change(
            [&](PairedList::Content &content) { content.collectors = collectors; }, &error);
    }

    std::unique_ptr<TestFolder> m_folder;
    std::unique_ptr<AppPaths> m_paths; // of the programs that follow
};

void CollectorWatchTest::init()
{
    m_folder = std::make_unique<TestFolder>(u"this"_s);
    m_paths = std::make_unique<AppPaths>(folder(u"this"_s));
}

void CollectorWatchTest::pairsOnceWithTheCollectorOfThisComputer()
{
    RunningCollector own(folder(u"this"_s), u"Own"_s);
    CollectorWatch watcher(*m_paths, TokenKind::Watcher, quick());
    CollectorWatch ui(*m_paths, TokenKind::Ui, quick());
    QVERIFY(watcher.start() && ui.start());
    for (const CollectorWatch *watch : {&watcher, &ui}) {
        QTRY_VERIFY(watch->current() && watch->current()->isAnswering());
        QCOMPARE(watch->current()->name(), u"Own"_s);
        QVERIFY(watch->current()->collector().isLocal);
    }
    // One entry, whose removal ends both.
    QCOMPARE(own->machines().list().size(), 1);
    QVERIFY(own->machines().list().first().isLocal);
    own->machines().remove(1);
    for (const CollectorWatch *watch : {&watcher, &ui})
        QTRY_COMPARE(watch->current()->state(), CollectorLink::State::Removed);
    // And it is not paired again behind the user's back.
    handleEventsFor(300ms);
    watcher.lookNow();
    QVERIFY(own->machines().list().isEmpty());
}

void CollectorWatchTest::leavesAnOwnOneAloneThatWasTakenOff()
{
    RunningCollector own(folder(u"this"_s), u"Own"_s);
    CollectorWatch watch(*m_paths, TokenKind::Watcher, quick());
    QVERIFY(watch.start());
    QTRY_VERIFY(watch.current() && watch.current()->isAnswering());
    QString error;
    QVERIFY2(watch.forget(watch.current()->id(), &error), qPrintable(error));
    QVERIFY(watch.links().empty());
    QVERIFY(!watch.current());
    QTRY_VERIFY(own->machines().list().isEmpty()); // it was told
    watch.lookNow();
    handleEventsFor(300ms);
    QVERIFY(watch.links().empty());
}

void CollectorWatchTest::pairsAgainWithAnOwnOneThatTakesItForAnother_data()
{
    QTest::addColumn<bool>("isSecondary");
    QTest::newRow("a primary, which takes its events") << false;
    // It answers 503 others_off: this computer's own events would wait for good.
    QTest::newRow("a secondary that takes no other computers") << true;
}

// As "Connect to a Collector..." leaves it, when the user picks the one of this computer.
void CollectorWatchTest::pairsAgainWithAnOwnOneThatTakesItForAnother()
{
    QFETCH(bool, isSecondary);
    QJsonObject role;
    if (isSecondary) {
        role = RunningCollector::secondaryOf(u"Home"_s);
        role.remove("other_computers"_L1);
    }
    RunningCollector own(folder(u"this"_s), u"Own"_s, role);
    KnownCollector known = pairedWith(own, u"Own"_s);
    known.byHand = {{u"localhost"_s, own.port()}};
    own->machines().add({u"desk"_s, TokenHash::of("r-desk"), TokenHash::of("u-desk"), false});
    RunningCollector away(folder(u"away"_s), u"Away"_s);
    QVERIFY(store({known, pairedWith(away, u"Away"_s)}));

    CollectorWatch watcher(*m_paths, TokenKind::Watcher, quick());
    CollectorWatch ui(*m_paths, TokenKind::Ui, quick());
    QVERIFY(watcher.start() && ui.start());
    for (const CollectorWatch *watch : {&watcher, &ui}) {
        QTRY_VERIFY(watch->link(known.id)->collector().isLocal);
        QTRY_VERIFY(watch->link(known.id)->isAnswering());
        // The first still, with the address that was typed.
        QCOMPARE(watch->links().front()->id(), known.id);
        QCOMPARE(watch->links().front()->collector().byHand, known.byHand);
    }
    // In place of the old entry, once, and the other computer stays.
    const auto isOnceMore = [&own] {
        const QList<Machine> machines = own->machines().list();
        return machines.size() != 2 || machines.first().name != "desk"_L1 ||
               !machines.last().isLocal || machines.last().id != 3;
    };
    QVERIFY(!isOnceMore());
    QVERIFY(staysFalse(isOnceMore, 500ms));
}

// Watcher and the UI, as one: the yes is in the list that both read.
void CollectorWatchTest::usesAnotherOneOnceTheUserSaysSo()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    RunningCollector laptop(folder(u"laptop"_s), u"Laptop"_s);
    QVERIFY(store({pairedWith(home, u"Home"_s), pairedWith(laptop, u"Laptop"_s)}));
    auto now = std::make_shared<CollectorRanking::Time>(1000s);
    const auto clock = [now] { return *now; };
    CollectorWatch ui(*m_paths, TokenKind::Ui, quick(), clock);
    CollectorWatch watcher(*m_paths, TokenKind::Watcher, quick(), clock);
    QVERIFY(ui.start() && watcher.start());
    QTRY_VERIFY(ui.main()->isAnswering() && watcher.main()->isAnswering());
    QTRY_VERIFY(ui.links().back()->isAnswering() && watcher.links().back()->isAnswering());
    QCOMPARE(ui.current()->name(), u"Home"_s);
    home.stop();
    for (CollectorWatch *watch : {&ui, &watcher})
        QTRY_COMPARE_WITH_TIMEOUT(watch->main()->state(), CollectorLink::State::Silent, 15000);
    QVERIFY(!ui.offered());
    *now += 11s;
    QSignalSpy told(&ui, &CollectorWatch::stateChanged);
    ui.decide();
    QVERIFY(ui.offered());
    QCOMPARE(ui.offered()->name(), u"Laptop"_s);
    QVERIFY(!told.isEmpty());
    QCOMPARE(ui.current()->name(), u"Home"_s);
    QCOMPARE(watcher.current()->name(), u"Home"_s);

    QString error;
    QVERIFY2(ui.useInstead(ui.offered()->id(), &error), qPrintable(error));
    QCOMPARE(ui.current()->name(), u"Laptop"_s);
    QVERIFY(!ui.offered());
    QTRY_COMPARE_WITH_TIMEOUT(watcher.current()->name(), u"Laptop"_s, 15000);
    QVERIFY2(watcher.useMain(&error), qPrintable(error));
    QCOMPARE(watcher.current()->name(), u"Home"_s);
    QTRY_COMPARE_WITH_TIMEOUT(ui.current()->name(), u"Home"_s, 15000);
}

void CollectorWatchTest::endsTheYesWhenTheMainOneIsBack()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    RunningCollector laptop(folder(u"laptop"_s), u"Laptop"_s);
    QVERIFY(store({pairedWith(home, u"Home"_s), pairedWith(laptop, u"Laptop"_s)}));
    home.stop();
    const PairedList list(*m_paths);
    const auto isAgreed = [&list] {
        QString error;
        return list.load(&error)->standIn.has_value();
    };
    QString error;
    QVERIFY(list.change(
        [](PairedList::Content &content) { content.useInstead(content.collectors.last().id); },
        &error));
    auto now = std::make_shared<CollectorRanking::Time>(1000s);
    CollectorWatch watch(*m_paths, TokenKind::Ui, quick(), [now] { return *now; });
    QVERIFY(watch.start()); // as after a restart
    QTRY_VERIFY_WITH_TIMEOUT(watch.current() && watch.current()->name() == "Laptop"_L1, 15000);
    QVERIFY(isAgreed());
    home.startAgain();
    QTRY_VERIFY_WITH_TIMEOUT(watch.main()->isAnswering(), 15000);
    QCOMPARE(watch.current()->name(), u"Laptop"_s);
    QVERIFY(isAgreed());
    *now += 61s;
    watch.decide();
    QCOMPARE(watch.current()->name(), u"Home"_s);
    QTRY_VERIFY(!isAgreed());
    // So the next time it stays there until the user is asked again.
    home.stop();
    QTRY_COMPARE_WITH_TIMEOUT(watch.main()->state(), CollectorLink::State::Silent, 15000);
    QCOMPARE(watch.current()->name(), u"Home"_s);
}

void CollectorWatchTest::asksNobodyWhilePaused()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    RunningCollector laptop(folder(u"laptop"_s), u"Laptop"_s);
    const KnownCollector main = pairedWith(home, u"Home"_s);
    QVERIFY(store({main}));
    CollectorWatch watch(*m_paths, TokenKind::Ui, quick());
    QVERIFY(watch.start());
    QTRY_VERIFY_WITH_TIMEOUT(watch.main()->isAnswering(), 15000);

    watch.setPaused(true);
    QVERIFY(watch.isPaused());
    QCOMPARE(watch.main()->state(), CollectorLink::State::Looking);
    QSignalSpy told(watch.main(), &CollectorLink::stateChanged);
    home.stop();
    watch.lookNow();
    // One that is paired meanwhile waits too.
    QVERIFY(store({main, pairedWith(laptop, u"Laptop"_s)}));
    watch.lookNow();
    QCOMPARE(watch.links().size(), size_t(2));
    handleEventsFor(1s); // many times what passes between two looks
    QCOMPARE(told.size(), 0);
    for (const auto &link : watch.links())
        QCOMPARE(link->state(), CollectorLink::State::Looking);
    QCOMPARE(watch.current()->name(), u"Home"_s);
    QVERIFY(!watch.offered());

    watch.setPaused(false);
    QTRY_VERIFY_WITH_TIMEOUT(watch.links().back()->isAnswering(), 15000);
    QTRY_COMPARE_WITH_TIMEOUT(watch.main()->state(), CollectorLink::State::Silent, 15000);
    home.startAgain();
    QTRY_VERIFY_WITH_TIMEOUT(watch.main()->isAnswering(), 15000);
}

// Strangers can take all the room for new connections. The open ones go on, so it is there.
void CollectorWatchTest::staysWhileItsStreamLives()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    RunningCollector laptop(folder(u"laptop"_s), u"Laptop"_s);
    QVERIFY(store({pairedWith(home, u"Home"_s), pairedWith(laptop, u"Laptop"_s)}));
    CollectorWatch watch(*m_paths, TokenKind::Ui, quick());
    QVERIFY(watch.start());
    QTRY_VERIFY(watch.current() && watch.current()->isAnswering());
    QTRY_VERIFY(watch.links().back()->isAnswering());
    CollectorLink &link = *watch.links().front();
    QPointer<PinnedReply> stream = link.client().follow("/stream");
    QSignalSpy heard(stream, &PinnedReply::received);
    QTRY_VERIFY(!heard.isEmpty());

    std::vector<std::unique_ptr<QTcpSocket>> strangers;
    for (int i = 0; i < QtHttpServer::Limits().strangers + 10; ++i) {
        strangers.push_back(std::make_unique<QTcpSocket>());
    }
    // One that is turned away comes back, or the link's own look would leave a place free.
    QTimer comeBack;
    connect(&comeBack, &QTimer::timeout, this, [&strangers, port = home.port()] {
        for (const auto &stranger : strangers) {
            if (stranger->state() == QAbstractSocket::UnconnectedState)
                stranger->connectToHost(QHostAddress::LocalHost, port);
        }
    });
    comeBack.start(5ms);
    // Until a new connection is turned away: at once, and not after a wait.
    std::optional<PinnedAnswer> answer;
    const QDeadlineTimer deadline(waitLimit());
    do {
        answer.reset();
        PinnedClient visitor(link.id()); // each with a connection of its own
        visitor.setAddress(u"127.0.0.1"_s, home.port());
        connect(visitor.send("GET", "/healthz"), &PinnedReply::finished, this,
                [&answer](const PinnedAnswer &given) { answer = given; });
        QTRY_VERIFY(answer);
    } while (answer->result == PinnedAnswer::Result::Answered && !deadline.hasExpired());
    QCOMPARE(answer->result, PinnedAnswer::Result::Unreachable);
    bool wasLost = false;
    connect(&link, &CollectorLink::stateChanged, this,
            [&] { wasLost = wasLost || !link.isAnswering(); });
    handleEventsFor(500ms); // it looks every 50 ms, and a search would take 100
    QVERIFY(stream);
    QVERIFY(!wasLost);
    QVERIFY(link.isAnswering());

    // A stream that has ended says nothing for it any more.
    comeBack.stop();
    strangers.clear();
    home.stop();
    QTRY_VERIFY_WITH_TIMEOUT(wasLost, 15000);
}

void CollectorWatchTest::findsItAgainAtAnotherPort()
{
    // In the same folder, as a test copy asks for collectors at a port of its own.
    RunningCollector own(folder(u"this"_s), u"Own"_s);
    // It ends with the answer, and the next search would only come after a pause.
    CollectorLink::Timing timing = quick();
    timing.searchFor = 5s;
    CollectorWatch watch(*m_paths, TokenKind::Watcher, timing);
    QVERIFY(watch.start());
    QTRY_VERIFY(watch.current() && watch.current()->isAnswering());
    const quint16 before = own.port();
    own.stop();
    own.start(0);
    QVERIFY(own.port() != before);
    QTRY_VERIFY_WITH_TIMEOUT(
        watch.current()->isAnswering() && watch.current()->place()->port == own.port(), 20000);
    QCOMPARE(watch.current()->client().port(), own.port());
    QString error;
    QCOMPARE(PairedList(*m_paths).load(&error)->collectors.first().last->port, own.port());
    QCOMPARE(own->machines().list().size(), 1);
}

// The first search is in vain, as when its answer is lost: the next one does not wait for a minute.
void CollectorWatchTest::searchesAgainSoon()
{
    RunningCollector own(folder(u"this"_s), u"Own"_s);
    const quint16 before = own.port();
    CollectorLink::Timing timing = quick();
    timing.firstSearchPause = 200ms;
    CollectorWatch watch(*m_paths, TokenKind::Watcher, timing);
    int searches = 0;
    connect(&watch.search(), &CollectorSearch::finished, this, [&searches] { ++searches; });
    QVERIFY(watch.start());
    QTRY_VERIFY(watch.current() && watch.current()->isAnswering());
    own.stop();
    QTRY_VERIFY(searches > 0);
    own.start(0);
    QVERIFY(own.port() != before);
    QTRY_VERIFY(watch.current()->isAnswering() && watch.current()->place()->port == own.port());
}

void CollectorWatchTest::triesTheAddressesByHand()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    KnownCollector known = pairedWith(home, u"Home"_s);
    known.byHand = {{u"localhost"_s, 1}, {u"localhost"_s, home.port()}};
    known.last.reset();
    QVERIFY(store({known}));
    CollectorWatch watch(*m_paths, TokenKind::Watcher, quick());
    QVERIFY(watch.start());
    QTRY_VERIFY(watch.links().front()->isAnswering());
    QCOMPARE(watch.links().front()->place(), (HostPort{u"localhost"_s, home.port()}));
}

void CollectorWatchTest::triesManyAddressesInTurn()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    std::vector<std::unique_ptr<QTcpServer>> others;
    int calls = 0;
    int open = 0;
    int most = 0;
    KnownCollector known = pairedWith(home, u"Home"_s);
    known.last.reset();
    for (int i = 0; i < kMostProbes + 4; ++i) {
        auto &other = others.emplace_back(std::make_unique<QTcpServer>());
        QVERIFY(other->listen(QHostAddress::LocalHost));
        connect(other.get(), &QTcpServer::newConnection, other.get(), [&, server = other.get()] {
            ++calls;
            most = std::max(most, ++open);
            QTcpSocket *socket = server->nextPendingConnection();
            // Held for a moment, so that they are open side by side.
            QTimer::singleShot(100ms, socket, [&open, socket] {
                --open;
                socket->close();
            });
        });
        known.byHand.append({u"127.0.0.1"_s, other->serverPort()});
    }
    known.byHand.append({u"127.0.0.1"_s, home.port()});
    QVERIFY(store({known}));
    CollectorWatch watch(*m_paths, TokenKind::Watcher, quick());
    QVERIFY(watch.start());
    QTRY_VERIFY(watch.links().front()->isAnswering());
    QCOMPARE(watch.links().front()->place()->port, home.port());
    QVERIFY2(calls >= kMostProbes, qPrintable(QString::number(calls)));
    QVERIFY2(most <= kMostProbes, qPrintable(QString::number(most)));
}

void CollectorWatchTest::givesNothingToAnotherKey()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    const KnownCollector known = pairedWith(home, u"Home"_s);
    home.stop();
    ListeningServer other(serverTls(testIdentity(u"other"_s)));
    KnownCollector moved = known;
    moved.last = HostPort{u"127.0.0.1"_s, other.port()};
    QVERIFY(store({moved}));
    CollectorWatch watch(*m_paths, TokenKind::Watcher, quick());
    QVERIFY(watch.start());
    QTRY_COMPARE_WITH_TIMEOUT(watch.links().front()->state(), CollectorLink::State::Silent, 15000);
    QVERIFY2(watch.links().front()->error().contains("another"_L1),
             qPrintable(watch.links().front()->error()));
    // Its key is looked at before anything is said.
    QCOMPARE(other.received(), QByteArray());
}

void CollectorWatchTest::saysThatItWasRemoved()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    QVERIFY(store({pairedWith(home, u"Home"_s)}));
    CollectorWatch watch(*m_paths, TokenKind::Watcher, quick());
    QVERIFY(watch.start());
    QTRY_VERIFY(watch.links().front()->isAnswering());
    home->machines().remove(1);
    QTRY_COMPARE(watch.links().front()->state(), CollectorLink::State::Removed);

    // Paired again, it goes on by itself, as the same entry.
    allowNext(home->pairing());
    CollectorPairer pairer(*m_paths);
    QSignalSpy paired(&pairer, &CollectorPairer::paired);
    connect(&pairer, &CollectorPairer::numberReady, &pairer, &CollectorPairer::confirm);
    QVERIFY(pairer.connectTo(u"127.0.0.1:%1"_s.arg(home.port())));
    QTRY_COMPARE(paired.size(), 1);
    QTRY_VERIFY(watch.links().front()->isAnswering());
    QCOMPARE(watch.links().size(), 1);
    QCOMPARE(home->machines().list().size(), 1);
}

void CollectorWatchTest::takesWhatAnotherProgramPaired()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    CollectorWatch watch(*m_paths, TokenKind::Watcher, quick());
    QVERIFY(watch.start());
    QVERIFY(watch.links().empty());
    QSignalSpy changed(&watch, &CollectorWatch::listChanged);
    QVERIFY(store({pairedWith(home, u"Home"_s)}));
    QTRY_VERIFY_WITH_TIMEOUT(watch.current() && watch.current()->isAnswering(), 10000);
    QVERIFY(!changed.isEmpty());
}

void CollectorWatchTest::goesOnWithADamagedList()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    const KnownCollector known = pairedWith(home, u"Home"_s);
    QVERIFY(store({known}));
    CollectorWatch watch(*m_paths, TokenKind::Watcher, quick());
    QVERIFY(watch.start());
    QTRY_VERIFY(watch.links().front()->isAnswering());
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^the paired collectors: "_s));
    QFile file(m_paths->collectorsFile());
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write("{");
    file.close();
    watch.lookNow();
    QVERIFY(!watch.error().isEmpty());
    QCOMPARE(watch.links().size(), 1);
}

// The file does not change after the read that failed, as when another program only had it open.
void CollectorWatchTest::readsAgainWhatItCouldNotRead()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    QVERIFY(store({pairedWith(home, u"Home"_s)}));
    QFile file(m_paths->collectorsFile());
    QVERIFY(file.open(QIODevice::ReadWrite));
    const QByteArray list = file.readAll();
    const QDateTime time = QDateTime::currentDateTime().addSecs(-60);
    const auto put = [&](const QByteArray &data) {
        return file.seek(0) && file.write(data) == data.size() && file.flush() &&
               file.setFileTime(time, QFileDevice::FileModificationTime);
    };
    QVERIFY(put(QByteArray(list.size(), ' ')));
    CollectorWatch watch(*m_paths, TokenKind::Watcher, quick());
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^the paired collectors: "_s));
    QVERIFY(!watch.start());
    QVERIFY(watch.links().empty());
    QVERIFY(put(list));
    watch.lookNow();
    QCOMPARE(watch.links().size(), 1);
    QVERIFY(watch.error().isEmpty());
}

void CollectorWatchTest::tellsWhoIsFollowed()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    RunningCollector laptop(folder(u"laptop"_s), u"Laptop"_s);
    const KnownCollector first = pairedWith(home, u"Home"_s);
    const KnownCollector second = pairedWith(laptop, u"Laptop"_s);
    QVERIFY(store({first, second}));
    CollectorWatch watch(*m_paths, TokenKind::Watcher, quick());
    QVERIFY(watch.start());
    QTRY_VERIFY(watch.current() && watch.links().back()->isAnswering());
    QSignalSpy moved(&watch, &CollectorWatch::currentChanged);
    QVERIFY(store({second, first})); // the user's new order
    QTRY_COMPARE_WITH_TIMEOUT(watch.current()->name(), u"Laptop"_s, 10000);
    QCOMPARE(moved.size(), 1);
    QVERIFY(store({first}));
    QTRY_COMPARE_WITH_TIMEOUT(watch.links().size(), 1, 10000);
    QCOMPARE(watch.current()->name(), u"Home"_s);
    QCOMPARE(moved.size(), 2);
}

// docs/protocol.md, "Moving to a new primary": Watcher asks for them when /healthz says a greater
// revision, and keeps them in the list. The UI only reads them there.
void CollectorWatchTest::keepsTheSecondariesOfEachCollector()
{
    constexpr int kLong = 30000;
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    const KnownCollector known = pairedWith(home, u"Home"_s);
    QVERIFY(store({known}));
    const auto kept = [this, &known] {
        QString error;
        const auto content = PairedList(*m_paths).load(&error);
        const KnownCollector *one = content ? content->find(known.id) : nullptr;
        return one ? one->successors : Successors();
    };
    Machines &machines = home->machines();
    QVERIFY(machines.allowSecondary(1, true));
    QVERIFY(machines.askSecondary(1)->isAllowed);
    const Successor laptop{u"Laptop"_s, Fingerprint::ofPublicKey("laptop")};
    QVERIFY(machines.nameCollector(1, laptop));

    // The UI's watch asks for nothing.
    CollectorWatch ui(*m_paths, TokenKind::Ui, quick());
    QVERIFY(ui.start());
    QTRY_VERIFY_WITH_TIMEOUT(ui.current() && ui.current()->isAnswering(), kLong);
    QCOMPARE(ui.current()->announcedSuccessors(), machines.successorsRevision());
    QVERIFY(staysFalse([&kept] { return kept().revision > 0; }, 300ms));

    CollectorWatch watcher(*m_paths, TokenKind::Watcher, quick());
    QVERIFY(watcher.start());
    QTRY_COMPARE_WITH_TIMEOUT(kept().revision, machines.successorsRevision(), kLong);
    QCOMPARE(kept().successors, QList{laptop});
    // Which the UI reads.
    QTRY_COMPARE_WITH_TIMEOUT(ui.current()->collector().successors.successors, QList{laptop},
                              kLong);

    // Taken back, it leaves the list at the next look.
    QVERIFY(machines.allowSecondary(1, false));
    QTRY_COMPARE_WITH_TIMEOUT(kept().revision, machines.successorsRevision(), kLong);
    QVERIFY(kept().successors.isEmpty());
}

HIGHRAVEN_TLS_TEST_MAIN(CollectorWatchTest)
#include "tst_collectorwatch.moc"
