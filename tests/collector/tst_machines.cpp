#include "TestServer.h"
#include "collector/MachineCommands.h"
#include "protocol/Json.h"
#include "qrcode/QrCode.h"
#include "secure/MachinePairer.h"
#include "secure/PairingLink.h"
#include "support/Wait.h"

#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

PairedMachine paired(const QString &name, bool isLocal = false)
{
    return {name, TokenHash::of("r-" + name.toUtf8()), TokenHash::of("u-" + name.toUtf8()),
            isLocal};
}

QStringList namesOf(const Machines &machines)
{
    QStringList names;
    for (const Machine &machine : machines.list())
        names.append(machine.name);
    return names;
}

} // namespace

// The paired machines, what their tokens may do, and the routes for them.
class MachinesTest : public QObject
{
    Q_OBJECT

private slots:
    void keepsThem();
    void givesEachTokenItsRights();
    void keepsViewersApart();
    void takesTheOwnerFromHereOnly();
    void refusesARemovedOne();
    void keepsWhatMayBeASecondary();
    void keepsOneEntryForItsOwnMachine();
    void notesWhenTheyWereHeardFrom();
    void listsAndRemovesThemOverTheApi();
    void letsAMachineLeave();
    void letsOnlyTheOwnerOpenPairing();
    void pairsThroughTheApi();
    void linksWhileItIsOpen();
    void drawsTheCodeInATerminal();
    void answersHealthzByTheToken();
    void keepsTheRevisionOfItsSuccessors();
    void keepsItsPrimarysMachines();

private:
    static Time noon() { return kNoon; }
};

void MachinesTest::keepsThem()
{
    TestBoard board;
    {
        Machines machines(board.store(), noon);
        QVERIFY(machines.isEmpty());
        machines.add(paired(u"laptop"_s));
        machines.add(paired(u"desktop"_s));
        QVERIFY(machines.remove(1));
    }
    Machines again(board.store(), noon);
    QVERIFY(!again.isEmpty());
    QCOMPARE(namesOf(again), QStringList{u"desktop"_s});
    QVERIFY(again.accessOf("Bearer u-desktop", false).everything);
    QVERIFY(again.accessOf("Bearer u-laptop", false).wasRemoved);
    // Its ID is never used again.
    again.add(paired(u"another"_s));
    QCOMPARE(again.list().last().id, 3);
}

void MachinesTest::givesEachTokenItsRights()
{
    TestBoard board;
    Machines machines(board.store(), noon);
    QVERIFY(machines.accessOf("Bearer ", true).isNone());
    machines.add(paired(u"laptop"_s));
    const Access watcher = machines.accessOf("Bearer r-laptop", false);
    QVERIFY(watcher.sendEvents && watcher.readNotices);
    QVERIFY(!watcher.everything && !watcher.openPairing);
    const Access ui = machines.accessOf("Bearer u-laptop", true);
    QVERIFY(ui.sendEvents && ui.readNotices && ui.everything);
    QVERIFY(!ui.openPairing); // also from the same computer
    QCOMPARE(ui.machine, 1);
    for (const QByteArray &wrong : {QByteArray(), QByteArray("Bearer "), QByteArray("u-laptop"),
                                    QByteArray("Bearer u-laptop "), QByteArray("Basic u-laptop")})
        QVERIFY2(machines.accessOf(wrong, true).isNone(), wrong);
}

// docs/protocol.md, "A viewer's token": a right of its own, none of a machine's, and in no list for
// a new primary.
void MachinesTest::keepsViewersApart()
{
    TestBoard board;
    const Successor home{u"Home"_s, Fingerprint::ofPublicKey("home")};
    {
        Machines machines(board.store(), noon);
        machines.add(paired(u"laptop"_s));
        const qint64 revision = machines.successorsRevision();
        QSignalSpy successors(&machines, &Machines::successorsChanged);
        for (const QString &name : {u"phone"_s, u"tablet"_s, u"old phone"_s}) {
            PairedMachine viewer;
            viewer.name = name;
            viewer.viewerToken = TokenHash::of("v-" + name.toUtf8());
            machines.add(viewer);
        }
        QVERIFY(machines.remove(4));
        QCOMPARE(machines.successorsRevision(), revision);
        QCOMPARE(successors.size(), 0);
        QVERIFY(machines.isViewer(2));
        QVERIFY(!machines.isViewer(1) && !machines.isViewer(4) && !machines.isViewer(9));
        QVERIFY(!machines.askSecondary(2));
        QVERIFY(!machines.allowSecondary(2, true));
        QVERIFY(!machines.nameCollector(2, home));
    }
    Machines again(board.store(), noon);
    QCOMPARE(namesOf(again), (QStringList{u"laptop"_s, u"phone"_s, u"tablet"_s}));
    QVERIFY(!again.list().first().isViewer && again.list().at(1).isViewer);
    QVERIFY(again.list().at(1).secondary.isEmpty() && !again.list().at(1).isLocal);
    const Access phone = again.accessOf("Bearer v-phone", true);
    QVERIFY(phone.view && !phone.isNone());
    QVERIFY(!phone.sendEvents && !phone.readNotices && !phone.everything && !phone.openPairing &&
            !phone.copySettings && !phone.claimNotices());
    QCOMPARE(phone.machine, 2);
    QVERIFY(phone.isOtherComputer);
    QVERIFY(again.accessOf("Bearer v-old phone", false).wasRemoved);
    QVERIFY(!again.accessOf("Bearer u-laptop", false).view);
    QCOMPARE(again.list().at(1).lastHeard, kNoon);
    QCOMPARE(again.successorMachines(home).machines.size(), 1);
    QCOMPARE(again.successorMachines(home).machines.first().name, u"laptop"_s);
}

void MachinesTest::takesTheOwnerFromHereOnly()
{
    TestBoard board;
    Machines machines(board.store(), noon);
    machines.setOwner(TokenHash::of("owner"));
    QVERIFY(machines.accessOf("Bearer owner", true).openPairing);
    QVERIFY(machines.accessOf("Bearer owner", false).isNone());
    machines.add(paired(u"laptop"_s)); // and the list that changes keeps it
    QVERIFY(machines.accessOf("Bearer owner", true).openPairing);
}

void MachinesTest::refusesARemovedOne()
{
    TestBoard board;
    Machines machines(board.store(), noon);
    machines.add(paired(u"laptop"_s));
    machines.add(paired(u"desktop"_s));
    QSignalSpy removed(&machines, &Machines::removed);
    QVERIFY(machines.remove(1));
    QCOMPARE(removed.size(), 1);
    QCOMPARE(removed.first().first().toLongLong(), 1);
    for (const QByteArray &token : {QByteArray("Bearer r-laptop"), QByteArray("Bearer u-laptop")}) {
        const Access access = machines.accessOf(token, false);
        QVERIFY(access.isNone());
        QVERIFY(access.wasRemoved);
    }
    QVERIFY(!machines.accessOf("Bearer u-desktop", false).isNone());
    QVERIFY(!machines.remove(1));
    QVERIFY(!machines.remove(99));
}

void MachinesTest::keepsWhatMayBeASecondary()
{
    TestBoard board;
    QByteArray token;
    {
        Machines machines(board.store(), noon);
        machines.add(paired(u"laptop"_s));
        PairedMachine desk = paired(u"desk"_s);
        desk.collectorToken = TokenHash::of("c-desk");
        machines.add(desk);
        QVERIFY(machines.askSecondary(1));
        QVERIFY(!machines.askSecondary(1)->isAllowed);
        QVERIFY(!machines.askSecondary(99));
        QVERIFY(!machines.allowSecondary(99, true));
        QCOMPARE(machines.list().first().secondary, u"asked"_s);
        QCOMPARE(machines.list().last().secondary, u"allowed"_s);
        const Access desks = machines.accessOf("Bearer c-desk", false);
        QVERIFY(desks.copySettings && !desks.readNotices && !desks.everything && !desks.sendEvents);
        QCOMPARE(desks.machine, 2);
        QVERIFY(!desks.isNone());

        QSignalSpy revoked(&machines, &Machines::secondaryRevoked);
        QVERIFY(machines.allowSecondary(1, true));
        QCOMPARE(revoked.size(), 0);
        token = machines.askSecondary(1)->token;
        QVERIFY(machines.accessOf("Bearer " + token, false).copySettings);
        QVERIFY(machines.allowSecondary(2, false));
        QCOMPARE(revoked.size(), 1);
        QCOMPARE(revoked.first().first().toLongLong(), 2);
    }
    Machines again(board.store(), noon);
    QCOMPARE(again.list().first().secondary, u"allowed"_s);
    QVERIFY(again.list().last().secondary.isEmpty());
    QVERIFY(again.accessOf("Bearer " + token, false).copySettings);
    const Access revoked = again.accessOf("Bearer c-desk", false);
    QVERIFY(revoked.isNone() && revoked.wasRevoked && !revoked.wasRemoved);
    QVERIFY(again.remove(1));
    QVERIFY(again.accessOf("Bearer " + token, false).wasRemoved);
}

void MachinesTest::keepsOneEntryForItsOwnMachine()
{
    TestBoard board;
    Machines machines(board.store(), noon);
    machines.add(paired(u"desktop"_s));
    machines.add(paired(u"here"_s, true));
    QSignalSpy removed(&machines, &Machines::removed);
    machines.add(paired(u"again"_s, true));
    QCOMPARE(namesOf(machines), (QStringList{u"desktop"_s, u"again"_s}));
    QCOMPARE(removed.size(), 1);
    QVERIFY(machines.accessOf("Bearer u-here", true).wasRemoved);
    QVERIFY(machines.accessOf("Bearer u-again", true).everything);

    // Also when it was paired over the network meanwhile, as another computer.
    machines.add(paired(u"as another"_s));
    PairedMachine own = paired(u"own"_s, true);
    own.replacedToken = "u-as another";
    machines.add(own);
    QCOMPARE(namesOf(machines), (QStringList{u"desktop"_s, u"own"_s}));
    QVERIFY(machines.accessOf("Bearer u-as another", true).wasRemoved);
    QVERIFY(machines.accessOf("Bearer u-desktop", true).everything);
}

void MachinesTest::notesWhenTheyWereHeardFrom()
{
    TestBoard board;
    const auto clock = [&board] { return board.time(); };
    {
        Machines machines(board.store(), clock);
        machines.add(paired(u"laptop"_s));
        QVERIFY(!isSet(machines.list().first().lastHeard));
        machines.accessOf("Bearer r-laptop", false);
        QCOMPARE(machines.list().first().lastHeard, kNoon);
        board.setTime(kNoon + 1min);
        machines.accessOf("Bearer r-laptop", false);
        QCOMPARE(machines.list().first().lastHeard, kNoon + 1min);
    }
    // The database is not written for each request.
    Machines again(board.store(), clock);
    QCOMPARE(again.list().first().lastHeard, kNoon);
    board.setTime(kNoon + 10min);
    again.accessOf("Bearer r-laptop", false);
    QCOMPARE(Machines(board.store(), clock).list().first().lastHeard, kNoon + 10min);
}

void MachinesTest::listsAndRemovesThemOverTheApi()
{
    TestServer server;
    server.machines.add(paired(u"desktop"_s));
    const auto answer = server.get(u"/machines"_s);
    QCOMPARE(answer.status, 200);
    const auto machines = fromJsonArray<Machine>(answer.json.value("machines"_L1).toArray());
    QCOMPARE(machines.size(), 2);
    QCOMPARE(machines.first().name, u"laptop"_s);
    QVERIFY(machines.first().isAsking && !machines.last().isAsking);
    QCOMPARE(machines.first().lastHeard, kNoon);

    QCOMPARE(server.send("DELETE", u"/machines/2"_s).status, 204);
    QCOMPARE(server.send("DELETE", u"/machines/2"_s).status, 404);
    QCOMPARE(server.send("DELETE", u"/machines/x"_s).status, 404);
    QCOMPARE(server.machines.list().size(), 1);

    QNetworkRequest request = server.request(u"/machines"_s);
    request.setRawHeader("Authorization", "Bearer " + kWatcherToken.toUtf8());
    QCOMPARE(server.send("GET", request, {}).status, 403);
}

void MachinesTest::letsAMachineLeave()
{
    TestServer server;
    QCOMPARE(server.send("DELETE", u"/machines/this"_s).status, 204);
    const auto answer = server.get(u"/sessions"_s);
    QCOMPARE(answer.status, 401);
    QCOMPARE(answer.json.value("error"_L1).toString(), u"removed"_s);
    // The owner is no machine.
    QNetworkRequest request = server.request(u"/machines/this"_s);
    request.setRawHeader("Authorization", "Bearer " + kOwnerToken.toUtf8());
    QCOMPARE(server.send("DELETE", request, {}).status, 404);
}

void MachinesTest::letsOnlyTheOwnerOpenPairing()
{
    TestServer server;
    for (const QString &token : {kToken, kWatcherToken}) {
        for (const QByteArray &method : {QByteArray("GET"), QByteArray("POST")}) {
            QNetworkRequest request = server.request(u"/pairing"_s);
            request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
            QCOMPARE(server.send(method, request, {}).status, 403);
        }
    }
    QVERIFY(!server.pairing.isOpen());
}

void MachinesTest::pairsThroughTheApi()
{
    TestServer server;
    const auto asOwner = [&server](const QByteArray &method, const QString &path,
                                   const QJsonObject &body = {}) {
        QNetworkRequest request = server.request(path);
        request.setRawHeader("Authorization", "Bearer " + kOwnerToken.toUtf8());
        return server.send(method, request,
                           body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson());
    };
    QCOMPARE(PairingState::fromJson(asOwner("GET", u"/pairing"_s).json).whyClosed, u"not_opened"_s);
    const auto opened = PairingState::fromJson(asOwner("POST", u"/pairing"_s).json);
    QVERIFY(opened.isOpen);
    QVERIFY(opened.secondsLeft > 290 && opened.secondsLeft <= 300);

    MachinePairer pairer(u"tablet"_s);
    pairer.setPollInterval(20ms);
    QSignalSpy number(&pairer, &MachinePairer::numberReady);
    QSignalSpy done(&pairer, &MachinePairer::paired);
    pairer.start(u"127.0.0.1"_s, server.server.port(), TestServer::identity().fingerprint());
    QTRY_COMPARE(number.size(), 1);
    QCOMPARE(number.first().at(1).toString(), u"Home"_s);
    QTRY_VERIFY(!server.pairing.state().request.id.isEmpty());
    const auto state = PairingState::fromJson(asOwner("GET", u"/pairing"_s).json);
    QCOMPARE(state.request.machine, u"tablet"_s);
    QCOMPARE(state.request.number, number.first().first().toString());

    QCOMPARE(asOwner("PUT", u"/pairing/other"_s, {{"allow"_L1, true}}).status, 404);
    QCOMPARE(asOwner("PUT", u"/pairing/"_s + state.request.id, {{"allow"_L1, 1}}).status, 400);
    QCOMPARE(asOwner("PUT", u"/pairing/"_s + state.request.id, {{"allow"_L1, true}}).status, 200);
    pairer.confirm();
    QTRY_COMPARE(done.size(), 1);
    const auto collector = done.first().first().value<PairedCollector>();
    QCOMPARE(server.machines.list().last().name, u"tablet"_s);
    QVERIFY(server.machines.accessOf("Bearer " + collector.tokens.ui, false).everything);
    QCOMPARE(PairingState::fromJson(asOwner("GET", u"/pairing"_s).json).whyClosed, u"paired"_s);
}

// docs/protocol.md, "The pairing link".
void MachinesTest::linksWhileItIsOpen()
{
    TestServer server;
    QString link = u"highraven:pair?first"_s;
    server.pairing.setLinkSource([&link] { return link; });
    const auto asOwner = [&server](const QByteArray &method) {
        QNetworkRequest request = server.request(u"/pairing"_s);
        request.setRawHeader("Authorization", "Bearer " + kOwnerToken.toUtf8());
        return PairingState::fromJson(server.send(method, request, {}).json);
    };
    QCOMPARE(asOwner("GET").link, QString());
    QCOMPARE(asOwner("POST").link, link);
    QCOMPARE(asOwner("GET").link, link);
    QCOMPARE(asOwner("DELETE").link, QString());
    QCOMPARE(asOwner("GET").link, QString());
    link = u"highraven:pair?second"_s; // the computer has another address meanwhile
    QCOMPARE(asOwner("POST").link, link);
}

void MachinesTest::drawsTheCodeInATerminal()
{
    const PairingLink place{{QHostAddress(u"192.0.2.10"_s), QHostAddress(u"198.51.100.4"_s)},
                            47611,
                            u"Home"_s,
                            TestServer::identity().fingerprint()};
    const QString link = place.toString();
    QCOMPARE(pairingCodeLines(link, std::nullopt), QStringList()); // a pipe or a file
    QCOMPARE(pairingCodeLines(QString(), std::nullopt), QStringList());

    const auto code = QrCode::of(link.toUtf8());
    QVERIFY(code);
    QVERIFY(code->fullSize() <= 80); // the usual window
    const QStringList drawn = pairingCodeLines(link, code->fullSize());
    QCOMPARE(drawn.sliced(1), code->terminalLines());
    QVERIFY(drawn.first().contains("phone or tablet"_L1));

    const QStringList narrow = pairingCodeLines(link, code->fullSize() - 1);
    QCOMPARE(narrow.size(), 1);
    QVERIFY(narrow.first().contains("192.0.2.10 or 198.51.100.4, port 47611"_L1));
    const QStringList none = pairingCodeLines(QString(), 80);
    QCOMPARE(none.size(), 1);
    QVERIFY(none.first().contains("type it there"_L1));
}

void MachinesTest::answersHealthzByTheToken()
{
    TestServer server;
    QCOMPARE(server.get(u"/healthz"_s).json.value("name"_L1).toString(), u"Home"_s);
    QNetworkRequest request = server.request(u"/healthz"_s);
    request.setRawHeader("Authorization", "Bearer another");
    QCOMPARE(server.send("GET", request, {}).json.value("error"_L1).toString(), u"unauthorized"_s);
    server.machines.remove(1);
    QCOMPARE(server.get(u"/healthz"_s).json.value("error"_L1).toString(), u"removed"_s);
}

// docs/protocol.md, "Moving to a new primary": the clock in milliseconds, or one more than the
// last, which a restart keeps.
void MachinesTest::keepsTheRevisionOfItsSuccessors()
{
    TestBoard board;
    Time now = kNoon;
    const auto clock = [&now] { return now; };
    const Successor laptop{u"Laptop"_s, Fingerprint::ofPublicKey("laptop")};
    qint64 revision = 0;
    {
        Machines machines(board.store(), clock);
        QCOMPARE(machines.successorsRevision(), 0);
        QSignalSpy changes(&machines, &Machines::successorsChanged);
        PairedMachine desk = paired(u"desk"_s);
        desk.collectorToken = TokenHash::of("c-desk");
        machines.add(desk);
        QCOMPARE(machines.successorsRevision(), kNoon.time_since_epoch().count());
        QCOMPARE(changes.size(), 1);
        QVERIFY(machines.nameCollector(1, laptop));
        QCOMPARE(machines.successorsRevision(), kNoon.time_since_epoch().count() + 1);
        QCOMPARE(machines.successors().successors, QList{laptop});
        QVERIFY(machines.nameCollector(1, laptop)); // the same again
        QVERIFY(!machines.nameCollector(9, laptop));
        QCOMPARE(changes.size(), 2);
        // Asking to be one changes neither list.
        machines.add(paired(u"tablet"_s));
        revision = machines.successorsRevision();
        QVERIFY(machines.askSecondary(2));
        QCOMPARE(machines.successorsRevision(), revision);
        now = kNoon + 1h;
        QVERIFY(machines.allowSecondary(2, true));
        revision = machines.successorsRevision();
        QCOMPARE(revision, (kNoon + 1h).time_since_epoch().count());
    }
    // A clock that went back still makes it grow.
    now = kNoon;
    Machines again(board.store(), clock);
    QCOMPARE(again.successorsRevision(), revision);
    QCOMPARE(again.successors().successors, QList{laptop});
    QVERIFY(again.remove(1));
    QCOMPARE(again.successorsRevision(), revision + 1);
    QVERIFY(again.successors().successors.isEmpty());
}

// A secondary's copy of the list: only a greater revision of the same primary replaces it.
void MachinesTest::keepsItsPrimarysMachines()
{
    TestBoard board;
    const Successor home{u"Home"_s, Fingerprint::ofPublicKey("home")};
    const SuccessorMachines::Machine desk{u"desk"_s,
                                          TokenHash::of("r-desk"),
                                          TokenHash::of("u-desk"),
                                          false,
                                          true,
                                          Successor{u"Desk"_s, Fingerprint::ofPublicKey("desk")}};
    const SuccessorMachines::Machine own{
        u"home"_s, TokenHash::of("r-home"), TokenHash::of("u-home"), true, false, std::nullopt};
    const SuccessorMachines first{10, home, {desk, own}};
    {
        Machines machines(board.store(), noon);
        QVERIFY(!machines.primaryMachines());
        QVERIFY(machines.keepPrimaryMachines(first));
        QCOMPARE(machines.primaryMachines(), first);
        // An older one, or the same again.
        QVERIFY(!machines.keepPrimaryMachines({9, home, {own}}));
        QVERIFY(!machines.keepPrimaryMachines({10, home, {own}}));
        QCOMPARE(machines.primaryMachines(), first);
    }
    Machines again(board.store(), noon);
    QCOMPARE(again.primaryMachines(), first);
    QVERIFY(again.keepPrimaryMachines({11, home, {own}}));
    QCOMPARE(again.primaryMachines()->machines, QList{own});
    // Another primary's, whatever its revision.
    const SuccessorMachines other{2, {u"Away"_s, Fingerprint::ofPublicKey("away")}, {desk}};
    QVERIFY(again.keepPrimaryMachines(other));
    QCOMPARE(again.primaryMachines(), other);
    again.dropPrimaryMachines();
    QVERIFY(!again.primaryMachines());
    QVERIFY(!Machines(board.store(), noon).primaryMachines());
}

QTEST_GUILESS_MAIN(MachinesTest)
#include "tst_machines.moc"
