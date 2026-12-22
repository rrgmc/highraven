// Several collectors and one Watcher, all as the real programs, on loopback and in folders of the
// test: pairing by the commands, a collector that goes away and comes back, one that has moved, a
// stranger at a known address, and a machine that is removed.
#include "CollectorPrograms.h"
#include "secure/MachinePairing.h"

#include <QJsonArray>
#include <QJsonObject>

#include <cstdio>
#include <utility>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

// Once the limit is over it says why.
#define WAIT_UNTIL(condition, limit)                                                               \
    do {                                                                                           \
        if (!waitUntil([&] { return condition; }, limit)) {                                        \
            step(("in vain: " #condition "\n" + storyOf(laptop)).constData());                     \
            QFAIL("waited in vain for " #condition);                                               \
        }                                                                                          \
    } while (false)

class SeveralCollectorsTest : public QObject
{
    Q_OBJECT

private slots:
    void init() { m_since.start(); }
    void pairsAndFollows();
    void refusedByHand();
    void findsOneThatHasMoved();
    void pairsAPhoneInATerminal();

private:
    // At once, unlike the messages of Qt Test, which come when a test function has ended: one that
    // is stopped for its time limit says only this.
    void step(const char *what) const
    {
        std::fprintf(stderr, "%6.1f s: %s\n", static_cast<double>(m_since.elapsed()) / 1000, what);
        std::fflush(stderr);
    }
    // Both commands, each with its user. `first` is what the machine's user types to choose.
    void pair(const Machine &machine, const CollectorProgram &collector,
              const QStringList &arguments, const QByteArray &choice = {}, bool agree = true);

    QElapsedTimer m_since;
};

void SeveralCollectorsTest::pair(const Machine &machine, const CollectorProgram &collector,
                                 const QStringList &arguments, const QByteArray &choice, bool agree)
{
    pairWith(machine, collector, arguments, choice, agree);
}

void SeveralCollectorsTest::pairsAndFollows()
{
    CollectorProgram home(u"Home"_s);
    CollectorProgram office(u"Office"_s);
    QVERIFY(home.start());
    QVERIFY(office.start());
    const Machine laptop(u"laptop"_s);
    pair(laptop, home, {home.place()});
    if (QTest::currentTestFailed())
        return;
    pair(laptop, office, {office.place()});
    if (QTest::currentTestFailed())
        return;
    step("both are paired");
    QCOMPARE(home.machines().size(), 1);
    QCOMPARE(home.machines()[0]["name"_L1].toString(), u"laptop"_s);

    QCOMPARE(laptop.command({u"start"_s})->run(), true);
    WAIT_UNTIL(laptop.collector(u"Home"_s)["followed"_L1].toBool(), 30000);
    step("the main one is followed");
    laptop.work(u"one"_s);
    WAIT_UNTIL(home.events() == QStringList{u"one"_s}, 30000);
    WAIT_UNTIL(office.events() == QStringList{u"one"_s}, 30000);
    step("both have the first event");

    // The main one stops. The other goes on getting events at once, and is followed when the user
    // says so.
    const QString tooEarly = laptop.say({u"collectors"_s, u"use"_s, u"Office"_s});
    QVERIFY2(tooEarly.contains("only used while"_L1), qPrintable(tooEarly));
    QVERIFY(home.stop());
    QVERIFY(laptop.work(u"two"_s) < 5000); // no session waits for it
    WAIT_UNTIL(office.events() == (QStringList{u"one"_s, u"two"_s}), 10000);
    QVERIFY(laptop.collector(u"Home"_s)["followed"_L1].toBool());
    step("the other has the second");
    const QString agreed = laptop.say({u"collectors"_s, u"use"_s, u"Office"_s});
    QVERIFY2(agreed.contains("until \"Home\" is back"_L1), qPrintable(agreed));
    WAIT_UNTIL(laptop.collector(u"Office"_s)["followed"_L1].toBool(), 30000);
    step("the other is followed");
    laptop.work(u"three"_s);
    WAIT_UNTIL(office.events().size() == 3, 10000);
    QCOMPARE(laptop.collector(u"Home"_s)["queued"_L1].toInt(), 2);
    QCOMPARE(home.events(), QStringList{u"one"_s});
    step("the other has the third");

    // It comes back, and gets what it missed, once and in order. It is not followed yet.
    QVERIFY(home.start());
    const QStringList all{u"one"_s, u"two"_s, u"three"_s};
    WAIT_UNTIL(home.events() == all, 60000);
    step("the main one has what it missed");
    QVERIFY(laptop.collector(u"Office"_s)["followed"_L1].toBool());

    // Meanwhile a stranger with another key takes the place of the second one.
    const quint16 place = office.port();
    QVERIFY(office.stop());
    CollectorProgram stranger(u"Office"_s);
    QVERIFY(stranger.startAt(place));
    // There is nothing better than the main one now, steady or not.
    WAIT_UNTIL(laptop.collector(u"Home"_s)["followed"_L1].toBool(), 30000);
    step("the main one is followed again");
    laptop.work(u"four"_s);
    WAIT_UNTIL(home.events().size() == 4, 10000);
    QVERIFY(!laptop.collector(u"Office"_s)["reached"_L1].toBool());
    QVERIFY(laptop.collector(u"Office"_s)["queued"_L1].toInt() >= 1);
    QCOMPARE(stranger.events(), QStringList());
    QCOMPARE(stranger.machines().size(), 0);
    step("the stranger got nothing");
    QVERIFY(stranger.stop());
    QVERIFY(office.start());
    WAIT_UNTIL(office.events() == all + QStringList{u"four"_s}, 60000);
    step("the other has what it missed");

    // Where there is no screen, its owner lets it work as a secondary, and takes that back.
    for (const auto &[word, state] : {std::pair{u"allow-secondary"_s, u"allowed"_s},
                                      std::pair{u"deny-secondary"_s, QString()}}) {
        Program secondary(u"highraven-collector"_s,
                          office.command({u"machines"_s, word, u"laptop"_s}));
        QVERIFY(secondary.run());
        QVERIFY2(secondary.process().exitCode() == 0, secondary.errorOutput().constData());
        QCOMPARE(office.machines().first()["secondary"_L1].toString(), state);
    }
    Program nobody(u"highraven-collector"_s,
                   office.command({u"machines"_s, u"allow-secondary"_s, u"nobody"_s}));
    QVERIFY(nobody.run());
    QCOMPARE(nobody.process().exitCode(), 1);
    step("a secondary allowed and taken back");

    // Its categories, too.
    const auto categories = [&office](const QStringList &arguments) {
        Program program(u"highraven-collector"_s,
                        office.command(QStringList{u"categories"_s} + arguments));
        return program.run() && program.process().exitCode() == 0
                   ? QString::fromUtf8(program.output()).simplified()
                   : u"failed: "_s + QString::fromUtf8(program.errorOutput()).simplified();
    };
    QCOMPARE(categories({}), u"there is no category"_s);
    QCOMPARE(categories({u"add"_s, u"Client work"_s, u"#3b82f6"_s}), u"1 #3b82f6 Client work"_s);
    QVERIFY(categories({u"add"_s, u"client WORK"_s}).startsWith("failed: "_L1));
    QVERIFY(categories({u"add"_s, u"Home"_s, u"#22c55e"_s}).endsWith("2 #22c55e Home"_L1));
    QCOMPARE(categories({u"rename"_s, u"home"_s, u"Garden"_s}),
             u"1 #3b82f6 Client work 2 #22c55e Garden"_s);
    QCOMPARE(categories({u"move"_s, u"Garden"_s, u"1"_s}),
             u"1 #22c55e Garden 2 #3b82f6 Client work"_s);
    QVERIFY(categories({u"move"_s, u"Garden"_s, u"3"_s}).startsWith("failed: "_L1));
    QCOMPARE(categories({u"colour"_s, u"Garden"_s, u"#eab308"_s}),
             u"1 #eab308 Garden 2 #3b82f6 Client work"_s);
    QCOMPARE(categories({u"remove"_s, u"Client work"_s}), u"1 #eab308 Garden"_s);
    QVERIFY(categories({u"remove"_s, u"nobody"_s}).contains("no category is called"_L1));
    step("its categories");

    // Removed at the collector: refused at once, and told so. The other one goes on.
    Program remove(u"highraven-collector"_s,
                   office.command({u"machines"_s, u"remove"_s, u"laptop"_s}));
    QVERIFY(remove.run());
    QVERIFY2(remove.process().exitCode() == 0, remove.errorOutput().constData());
    QCOMPARE(office.machines().size(), 0);
    laptop.work(u"five"_s);
    WAIT_UNTIL(home.events().size() == 5, 10000);
    WAIT_UNTIL(laptop.collector(u"Office"_s)["last_error"_L1].toString().contains("removed"_L1),
               30000);
    step("the other has removed it");
    QCOMPARE(office.events().size(), 4);
    const QString said = laptop.say({u"collectors"_s});
    QVERIFY2(said.contains("removed from the collector"_L1), qPrintable(said));

    // Paired again, it gets what came since, and the laptop is one machine there.
    pair(laptop, office, {office.place()});
    if (QTest::currentTestFailed())
        return;
    WAIT_UNTIL(office.events().size() == 5, 60000);
    QCOMPARE(office.machines().size(), 1);
    step("paired again, with all events");

    // Off the list from the machine's side: the collector forgets it too.
    const QString forgotten = laptop.say({u"collectors"_s, u"remove"_s, u"Office"_s});
    QVERIFY2(forgotten.contains("off the list"_L1), qPrintable(forgotten));
    QCOMPARE(office.machines().size(), 0);
    WAIT_UNTIL(laptop.status()["collectors"_L1].toArray().size() == 1, 30000);
    step("off the list");

    QCOMPARE(laptop.command({u"stop"_s})->run(), true);
    QVERIFY(!laptop.isRunning());
    QVERIFY(home.stop());
    QVERIFY(office.stop());
    QCOMPARE(home.events().size(), 5); // nothing twice
    QCOMPARE(office.events().size(), 5);
}

void SeveralCollectorsTest::refusedByHand()
{
    CollectorProgram home(u"Home"_s);
    QVERIFY(home.start());
    const Machine laptop(u"laptop"_s);
    pair(laptop, home, {home.place()}, {}, false);
    if (QTest::currentTestFailed())
        return;
    QCOMPARE(home.machines().size(), 0);
    QVERIFY(laptop.say({u"collectors"_s}).contains("no collector is paired"_L1));
    QVERIFY(home.stop());
}

// With the discovery port of one folder, as test copies have: so the collector shares the laptop's.
// Without its pairing.json it is a stranger's computer all the same.
void SeveralCollectorsTest::findsOneThatHasMoved()
{
    const Machine laptop(u"laptop"_s);
    CollectorProgram home(u"Home"_s, laptop.data());
    QVERIFY(home.start());
    pair(laptop, home, {}, "1\n"); // chosen from what discovery found
    if (QTest::currentTestFailed())
        return;
    const quint16 before = home.port();
    QVERIFY(home.stop());
    QVERIFY(home.startAt(0));
    QVERIFY(home.port() != before);
    QVERIFY(QFile::remove(laptop.paths().dataFolder(App::Collector) + u"/pairing.json"_s));

    QCOMPARE(laptop.command({u"start"_s})->run(), true);
    step("it has moved");
    laptop.work(u"one"_s);
    // Longer than the minute between two searches, as the answer to the first can be lost.
    WAIT_UNTIL(home.events() == QStringList{u"one"_s}, 80000);
    step("it was found");
    QCOMPARE(laptop.collector(u"Home"_s)["address"_L1].toString(), home.place());
    QCOMPARE(laptop.status()["collectors"_L1].toArray().size(), 1);
    QCOMPARE(laptop.command({u"stop"_s})->run(), true);
    QVERIFY(home.stop());
}

// A viewer (docs/protocol.md, "A viewer's token"), whose side the test plays: `pair` says what
// asks, and `machines` lists it, marked as such, and removes it.
void SeveralCollectorsTest::pairsAPhoneInATerminal()
{
    CollectorProgram home(u"Home"_s);
    QVERIFY(home.start());
    QString error;
    const auto local = LocalPairing::read(home.paths().dataFolder(App::Collector), &error);
    QVERIFY2(local, qPrintable(error));
    Program there(u"highraven-collector"_s, home.command({u"pair"_s}));
    there.start();
    QVERIFY2(there.waitForOutput("Open for pairing"), there.errorOutput().constData());

    MachinePairing phone(u"phone"_s);
    QJsonObject start = phone.start();
    start.insert("kind"_L1, "viewer"_L1);
    const auto reveal = phone.reveal(home.ask("POST", "/pair", start), local->fingerprint);
    QVERIFY(reveal);
    QCOMPARE(home.ask("POST", "/pair", *reveal)["state"_L1].toString(), u"waiting"_s);
    QVERIFY2(there.waitForOutput("(y/n)"), there.errorOutput().constData());
    QVERIFY(there.output().contains("\"phone\", a phone or tablet, wants to connect as a viewer"));
    QCOMPARE(numberIn(there.output()), phone.number().toLatin1());
    QVERIFY(type(there, "y\n"));
    QVERIFY2(there.waitForOutput("Allowed"), there.errorOutput().constData());
    const QJsonObject tokens = home.ask("POST", "/pair", phone.collect());
    QCOMPARE(tokens.keys(), QStringList{u"viewer_token"_s});
    QVERIFY(there.process().state() == QProcess::NotRunning || there.process().waitForFinished());
    QCOMPARE(there.process().exitCode(), 0);
    QCOMPARE(home.status()["machines"_L1].toInt(), 1);
    QCOMPARE(home.status()["other_machines"_L1].toInt(-1), 0); // it reports nothing

    const auto say = [&home](const QStringList &arguments) {
        Program program(u"highraven-collector"_s,
                        home.command(QStringList{u"machines"_s} + arguments));
        program.run();
        return QString::fromUtf8(program.output() + program.errorOutput()).simplified();
    };
    QVERIFY2(say({}).contains("1 phone (a viewer)"_L1), qPrintable(say({})));
    const QString refused = say({u"allow-secondary"_s, u"phone"_s});
    QVERIFY2(refused.contains("that is a viewer"_L1), qPrintable(refused));
    const QString removed = say({u"remove"_s, u"phone"_s});
    QVERIFY2(removed.contains("revoke them there"_L1), qPrintable(removed));
    QCOMPARE(say({}), u"no machine is paired"_s);
    QVERIFY(home.stop());
}

QTEST_GUILESS_MAIN(SeveralCollectorsTest)
#include "tst_severalcollectors.moc"
