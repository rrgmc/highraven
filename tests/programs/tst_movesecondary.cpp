// A secondary moving with its computer to a new primary, with every program as the real one, on
// loopback and in folders of the test (docs/protocol.md, "The secondaries move"): Home is lost for
// good, the laptop's secondary is made the primary, and the desk, whose collector is a secondary of
// Home too, moves there after one yes. Its collector then copies from the laptop's, and the mark
// made on the desk while it moved reaches the laptop's once.
#include "SecondaryPrograms.h"
#include "secure/Tls.h"
#include "tray/CollectorRole.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

#include <algorithm>
#include <cstdio>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

// Once the limit is over it says why, with what the desk's Reporter says of itself and has logged.
#define WAIT_UNTIL(condition, limit)                                                               \
    do {                                                                                           \
        if (!QTest::qWaitFor([&] { return condition; }, limit)) {                                  \
            step(("in vain: " #condition "\n" + storyOf(desk)).constData());                       \
            QFAIL("waited in vain for " #condition);                                               \
        }                                                                                          \
    } while (false)

class MoveSecondaryTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(useSystemTls()); }
    void init() { m_since.start(); }
    void movesWithItsComputer();

private:
    // At once, unlike the messages of Qt Test, which come when a test function has ended.
    void step(const char *what) const
    {
        std::fprintf(stderr, "%6.1f s: %s\n", static_cast<double>(m_since.elapsed()) / 1000, what);
        std::fflush(stderr);
    }

    QElapsedTimer m_since;
};

void MoveSecondaryTest::movesWithItsComputer()
{
    CollectorProgram home(u"Home"_s);
    QVERIFY(home.start());
    const qint64 work =
        home.ask("POST", "/categories", {{"name"_L1, "Work"_L1}})["id"_L1].toInteger();
    QVERIFY(work > 0);
    const Machine machine(u"laptop"_s);
    const Machine desk(u"desk"_s);
    pairWith(machine, home, {home.place()});
    if (QTest::currentTestFailed())
        return;
    pairWith(desk, home, {home.place()});
    if (QTest::currentTestFailed())
        return;
    const auto homeKnown = knownOf(desk, u"Home"_s);
    QVERIFY(homeKnown);

    // Both collectors are secondaries of Home, which names both as ones that may take its place.
    CollectorProgram laptop(u"Laptop"_s, machine.data());
    QString error = makeSecondary(laptop, machine, home, u"Home"_s, false);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    CollectorProgram secondary(u"Desk"_s, desk.data());
    error = makeSecondary(secondary, desk, home, u"Home"_s, false);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    WAIT_UNTIL(secondary.status()["copy"_L1]["state"_L1] == "copied"_L1, 60000);
    WAIT_UNTIL(home.ask("GET", "/successors")["successors"_L1].toArray().size() == 2, 60000);
    // The laptop's collector has the list in which the desk may be a secondary.
    const qint64 revision = home.ask("GET", "/successors")["revision"_L1].toInteger();
    WAIT_UNTIL(laptop.status()["copy"_L1]["machines"_L1]["revision"_L1].toInteger() == revision,
               60000);
    step("both collectors are secondaries of Home");

    // The desk's Reporter, which pairs with its own collector, and hears of the successors.
    const auto reporter = runReporter(desk);
    // Before the first event: one that came before it paired with its own collector goes to Home
    // alone.
    WAIT_UNTIL(!desk.collector(u"Desk"_s).isEmpty() &&
                   desk.collector(u"Desk"_s)["reached"_L1].toBool() &&
                   desk.collector(u"Home"_s)["reached"_L1].toBool(),
               60000);
    desk.work(u"one"_s);
    WAIT_UNTIL(home.events() == QStringList{u"one"_s}, 60000);
    WAIT_UNTIL(secondary.events() == QStringList{u"one"_s}, 60000);
    WAIT_UNTIL(knownOf(desk, u"Home"_s) &&
                   knownOf(desk, u"Home"_s)->successors.successors.size() == 2,
               60000);
    step("the desk knows Home's successors");

    // Home is lost for good, and the laptop's collector is made the primary, as Make This the
    // Primary does it.
    QVERIFY(home.stop());
    QVERIFY(laptop.stop());
    QVERIFY2(writePrimaryRole(laptop.paths(), QDateTime::currentDateTimeUtc(), &error),
             qPrintable(error));
    QVERIFY(laptop.startAsItIs());
    step("the laptop's collector is the primary");

    // What the desk does meanwhile waits for Home, and its collector goes on with its copy. A mark
    // made there waits for Home too.
    desk.work(u"two"_s);
    WAIT_UNTIL(desk.collector(u"Home"_s)["queued"_L1].toInteger() == 1, 30000);
    WAIT_UNTIL(secondary.events() == (QStringList{u"one"_s, u"two"_s}), 30000);
    WAIT_UNTIL(secondary.status()["copy"_L1]["state"_L1] == "waiting"_L1, 60000);
    QCOMPARE(mark(secondary, u"two"_s, "archived", {{"archived"_L1, true}}), 204);
    QCOMPARE(fileOf(secondary)["primary"_L1]["name"_L1].toString(), u"Home"_s);

    // Where the laptop is, as discovery does not find it in a test.
    desk.say({u"move"_s, laptop.place()});
    WAIT_UNTIL(desk.status()["moves"_L1]["offers"_L1].toArray().size() == 1, 120000);
    const auto move = desk.command({u"move"_s});
    move->start();
    QVERIFY2(move->waitForOutput("(y/n)"), move->errorOutput().constData());
    QVERIFY2(move->output().contains("Laptop is the new primary, in place of Home."),
             move->output().constData());
    QVERIFY(type(*move, "y\n"));
    QVERIFY(move->process().state() == QProcess::NotRunning || move->process().waitForFinished());
    QVERIFY2(move->process().exitCode() == 0, (move->output() + move->errorOutput()).constData());
    step("moved");

    // The desk's collector copies from the laptop's now.
    const auto laptopKnown = knownOf(desk, u"Laptop"_s);
    QVERIFY(laptopKnown && !laptopKnown->collectorToken.isEmpty());
    WAIT_UNTIL(secondary.status()["copy"_L1]["primary"_L1] == "Laptop"_L1 &&
                   secondary.status()["copy"_L1]["state"_L1] == "copied"_L1,
               60000);
    QCOMPARE(fileOf(secondary)["primary"_L1]["fingerprint"_L1].toString(),
             laptopKnown->id.toString());
    QCOMPARE(categoriesOf(secondary), categoriesOf(laptop));
    step("the desk's collector copies from the laptop's");

    // A change on the laptop reaches it, by the category's ID.
    QVERIFY(laptop.ask("PATCH", "/categories/" + QByteArray::number(work), {{"name"_L1, "Job"_L1}})
                .contains("id"_L1));
    WAIT_UNTIL(categoriesOf(secondary) == categoriesOf(laptop), 60000);
    QCOMPARE(categoriesOf(secondary).first()["name"_L1].toString(), u"Job"_s);
    QCOMPARE(secondary.ask("POST", "/categories", {{"name"_L1, "Mine"_L1}})["error"_L1].toString(),
             u"read_only"_s);

    // What waited for Home reaches the laptop, and the mark with it. A mark of a session that the
    // laptop did not have yet waits for the next round, which another mark begins at once.
    WAIT_UNTIL(laptop.events() == QStringList{u"two"_s}, 60000);
    desk.work(u"three"_s);
    WAIT_UNTIL(laptop.events() == (QStringList{u"two"_s, u"three"_s}), 60000);
    WAIT_UNTIL(secondary.events() == (QStringList{u"one"_s, u"two"_s, u"three"_s}), 60000);
    QCOMPARE(mark(secondary, u"three"_s, "category", {{"category"_L1, work}}), 204);
    WAIT_UNTIL(isArchived(laptop, u"two"_s) && categoryOf(laptop, u"three"_s) == work, 60000);
    WAIT_UNTIL(!secondary.status()["marks"_L1]["synced_at"_L1].toString().isEmpty() &&
                   secondary.status()["marks"_L1]["error"_L1].toString().isEmpty(),
               60000);
    step("the laptop has the mark");

    // Once: one archive of the session among the laptop's marks of the desk's sessions.
    const auto marks = askAs(*laptopKnown, laptopKnown->collectorToken, laptop, "GET", "/marks");
    QVERIFY2(marks.status == 200, marks.body.constData());
    const QJsonArray all = (*marks.json())["marks"_L1].toArray();
    QCOMPARE(std::ranges::count_if(all,
                                   [](const QJsonValue &one) {
                                       return one["session"_L1] == "claude:two"_L1 &&
                                              one.toObject().contains("archived"_L1);
                                   }),
             1);
    QCOMPARE(laptop.events(), (QStringList{u"two"_s, u"three"_s}));

    QVERIFY(reporter->stop());
    QVERIFY(secondary.stop());
    QVERIFY(laptop.stop());
}

QTEST_GUILESS_MAIN(MoveSecondaryTest)
#include "tst_movesecondary.moc"
